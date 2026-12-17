// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * xfsmanager.cpp — the XFS Manager (the msxfs.dll role)
 * ---------------------------------------------------------------------------
 * Implements the WFS* application API and the WFM* memory API, plus the two
 * pieces of state the Manager owns:
 *
 *   1. The REGISTRY  — logical name ("CurrencyDispenser1") -> provider class
 *      ("CDM"). Loaded from xfs_registry.ini, standing in for the real Windows
 *      registry key HKLM\SOFTWARE\XFS\LOGICAL_SERVICES\<name>.
 *
 *   2. The HANDLE TABLE — HSERVICE -> live ServiceProvider object, created on
 *      WFSOpen and destroyed on WFSClose.
 *
 * WFSGetInfo/WFSExecute just look up the SP by handle and forward the call —
 * exactly the routing job the real Manager does over the SPI.
 */
#include "xfsapi.h"
#include "spi.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdarg>
#include <ctime>
#include <map>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <set>
#include <queue>
#include <utility>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#ifndef _WIN32
#include <dlfcn.h>
#endif

#ifdef _WIN32
#include <windows.h>
/* -------- Faithful XFS registry read (Windows) -----------------------------
 * Real XFS discovers SPs through the registry, two levels deep:
 *   HKLM\SOFTWARE\XFS\LOGICAL_SERVICES\<name>   "provider" = <providerKey>
 *   HKLM\SOFTWARE\XFS\SERVICE_PROVIDERS\<key>    "class"    = CDM|PIN|IDC|SIU
 *                                                "dllname"  = C:\...\sp.dll
 * Import setup\xfs_registry.reg first (see setup\install_windows.ps1). On Linux
 * this whole block compiles out and the INI loader below is used instead. */
static std::string regReadString(HKEY root, const char* subkey, const char* value) {
    HKEY h; char buf[512]; DWORD len = sizeof(buf), type = 0;
    if (RegOpenKeyExA(root, subkey, 0, KEY_READ, &h) != ERROR_SUCCESS) return "";
    std::string out;
    if (RegQueryValueExA(h, value, NULL, &type, (LPBYTE)buf, &len) == ERROR_SUCCESS && len > 0)
        out.assign(buf, (buf[len - 1] == '\0') ? len - 1 : len);
    RegCloseKey(h);
    return out;
}
static bool loadRegistryWindows(std::map<std::string, std::string>& reg) {
    HKEY hLog;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\XFS\\LOGICAL_SERVICES",
                      0, KEY_READ, &hLog) != ERROR_SUCCESS)
        return false;
    char name[256]; DWORD idx = 0, nlen;
    for (;;) {
        nlen = sizeof(name);
        if (RegEnumKeyExA(hLog, idx++, name, &nlen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
            break;
        std::string logical(name, nlen);
        std::string provider = regReadString(HKEY_LOCAL_MACHINE,
            ("SOFTWARE\\XFS\\LOGICAL_SERVICES\\" + logical).c_str(), "provider");
        if (provider.empty()) continue;
        std::string cls = regReadString(HKEY_LOCAL_MACHINE,
            ("SOFTWARE\\XFS\\SERVICE_PROVIDERS\\" + provider).c_str(), "class");
        if (!cls.empty()) reg[logical] = cls;
    }
    RegCloseKey(hLog);
    if (!reg.empty())
        std::printf("[MANAGER] loaded %zu logical services from Windows registry\n", reg.size());
    return !reg.empty();
}
#endif  /* _WIN32 */

/* ===================  WFM* memory model  ================================= *
 * A "root" buffer tracks a list of child allocations made with WFMAllocateMore.
 * Freeing the root frees every child too — this is how a WFSRESULT with nested
 * arrays gets freed by one WFSFreeResult call, with no leaks.                 */
static std::map<void*, std::vector<void*> > g_roots;   /* root -> children */
static std::mutex g_memMutex;                          /* async workers alloc concurrently */

/* Trace to stdout AND xfs.log so device activity is visible with no console. */
void XfsLog(const char* fmt, ...) {
    static std::FILE* lf = std::fopen("xfs.log", "a");
    static std::mutex lm;
    char buf[512];
    va_list ap; va_start(ap, fmt); std::vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    std::lock_guard<std::mutex> lk(lm);
    std::fputs(buf, stdout); std::fflush(stdout);
    if (lf) { std::fputs(buf, lf); std::fflush(lf); }
}

extern "C" HRESULT WFMAllocateBuffer(ULONG ulSize, ULONG ulFlags, LPVOID* lppvData) {
    if (!lppvData) return WFS_ERR_INVALID_POINTER;
    void* p = std::malloc(ulSize ? ulSize : 1);
    if (!p) return WFS_ERR_INTERNAL_ERROR;
    if (ulFlags & WFS_MEM_ZEROINIT) std::memset(p, 0, ulSize);
    { std::lock_guard<std::mutex> lk(g_memMutex); g_roots[p] = std::vector<void*>(); }
    *lppvData = p;
    return WFS_SUCCESS;
}

extern "C" HRESULT WFMAllocateMore(ULONG ulSize, LPVOID lpvOriginal, LPVOID* lppvData) {
    if (!lppvData || !lpvOriginal) return WFS_ERR_INVALID_POINTER;
    void* p = std::malloc(ulSize ? ulSize : 1);
    if (!p) return WFS_ERR_INTERNAL_ERROR;
    std::memset(p, 0, ulSize);
    std::lock_guard<std::mutex> lk(g_memMutex);
    std::map<void*, std::vector<void*> >::iterator it = g_roots.find(lpvOriginal);
    if (it == g_roots.end()) { std::free(p); return WFS_ERR_INVALID_POINTER; }  /* not a root */
    it->second.push_back(p);
    *lppvData = p;
    return WFS_SUCCESS;
}

extern "C" HRESULT WFMFreeBuffer(LPVOID lpvData) {
    if (!lpvData) return WFS_ERR_INVALID_POINTER;
    std::lock_guard<std::mutex> lk(g_memMutex);
    std::map<void*, std::vector<void*> >::iterator it = g_roots.find(lpvData);
    if (it == g_roots.end()) return WFS_ERR_INVALID_POINTER;
    for (size_t i = 0; i < it->second.size(); ++i) std::free(it->second[i]);
    g_roots.erase(it);
    std::free(lpvData);
    return WFS_SUCCESS;
}

/* SP helper: WFSRESULT root + linked payload in one shot. */
void* NewResult(LPWFSRESULT* out, HSERVICE hService, HRESULT hr,
                DWORD commandCode, ULONG payloadSize) {
    LPWFSRESULT r = NULL;
    if (WFMAllocateBuffer(sizeof(WFSRESULT), WFS_MEM_ZEROINIT, (LPVOID*)&r) != WFS_SUCCESS)
        return NULL;
    r->hService = hService;
    r->hResult  = hr;
    r->u.dwCommandCode = commandCode;
    time_t now = time(NULL);
    struct tm* lt = localtime(&now);
    if (lt) {
        r->tsTimestamp.wYear = (WORD)(lt->tm_year + 1900);
        r->tsTimestamp.wMonth = (WORD)(lt->tm_mon + 1);
        r->tsTimestamp.wDay = (WORD)lt->tm_mday;
        r->tsTimestamp.wHour = (WORD)lt->tm_hour;
        r->tsTimestamp.wMinute = (WORD)lt->tm_min;
        r->tsTimestamp.wSecond = (WORD)lt->tm_sec;
    }
    void* payload = NULL;
    if (payloadSize) {
        if (WFMAllocateMore(payloadSize, r, &payload) != WFS_SUCCESS) {
            WFMFreeBuffer(r);
            return NULL;
        }
        r->lpBuffer = payload;
    }
    *out = r;
    return payload;
}

/* ===================  Manager state  ==================================== */
static bool                              g_started = false;
static std::map<std::string, std::string> g_registry;         /* logical -> class */
static std::map<HSERVICE, ServiceProvider*> g_handles;        /* handle -> SP */
static HSERVICE                          g_nextHandle = 1;
static std::mutex                        g_execMutex;         /* serializes device commands */
static std::vector<std::thread>          g_workers;           /* in-flight async workers */
static std::mutex                        g_workersMutex;

/* Load the "registry" (logical service -> provider class) from an INI file.
 * Real XFS reads HKLM\SOFTWARE\XFS\LOGICAL_SERVICES; we read a file so the
 * mapping is visible and editable. Searched relative to CWD and ../.          */
static void loadRegistry() {
#ifdef _WIN32
    /* On Windows, use the real registry first (like the real XFS Manager). */
    if (loadRegistryWindows(g_registry)) return;
    std::printf("[MANAGER] XFS registry keys not found; falling back to INI\n");
#endif
    const char* candidates[] = { "xfs_registry.ini", "../xfs_registry.ini",
                                 "xfs3x/xfs_registry.ini", "../xfs3x/xfs_registry.ini" };
    std::ifstream in;
    for (int i = 0; i < 4; ++i) { in.open(candidates[i]); if (in.is_open()) break; }
    if (!in.is_open()) {
        /* fall back to sane built-in defaults so the lab still runs */
        g_registry["CurrencyDispenser1"] = "CDM";
        g_registry["PinPad1"]            = "PIN";
        g_registry["CardReader1"]        = "IDC";
        std::printf("[MANAGER] no xfs_registry.ini found; using built-in defaults\n");
        return;
    }
    std::string line;
    bool inSection = false;
    while (std::getline(in, line)) {
        /* strip comments (; or #) and whitespace */
        size_t c = line.find_first_of(";#");
        if (c != std::string::npos) line = line.substr(0, c);
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) continue;
        size_t b = line.find_last_not_of(" \t\r\n");
        line = line.substr(a, b - a + 1);
        if (line.empty()) continue;
        if (line[0] == '[') { inSection = (line == "[LOGICAL_SERVICES]"); continue; }
        if (!inSection) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        /* trim both */
        key.erase(0, key.find_first_not_of(" \t")); key.erase(key.find_last_not_of(" \t") + 1);
        val.erase(0, val.find_first_not_of(" \t")); val.erase(val.find_last_not_of(" \t") + 1);
        if (!key.empty() && !val.empty()) g_registry[key] = val;
    }
    std::printf("[MANAGER] loaded %zu logical services from registry\n", g_registry.size());
}

/* ===================  Application API  ================================== */

extern "C" HRESULT WFSStartUp(DWORD /*dwVersionsRequired*/, LPWFSVERSION lpWFSVersion) {
    if (g_started) return WFS_ERR_ALREADY_STARTED;
    g_started = true;
    loadRegistry();
    if (lpWFSVersion) {
        lpWFSVersion->wVersion     = 0x0303;    /* report 3.03 */
        lpWFSVersion->wLowVersion  = 0x0300;
        lpWFSVersion->wHighVersion = 0x0303;
        std::strncpy(lpWFSVersion->szDescription, "XFS Lab Manager (teaching)", 255);
    }
    std::printf("[MANAGER] WFSStartUp -> XFS subsystem ready (v3.03)\n");
    return WFS_SUCCESS;
}

extern "C" HRESULT WFSCleanUp(void) {
    if (!g_started) return WFS_ERR_NOT_STARTED;
    /* join any in-flight async workers before tearing down the SPs they use */
    {
        std::lock_guard<std::mutex> lk(g_workersMutex);
        for (size_t i = 0; i < g_workers.size(); ++i)
            if (g_workers[i].joinable()) g_workers[i].join();
        g_workers.clear();
    }
    for (std::map<HSERVICE, ServiceProvider*>::iterator it = g_handles.begin();
         it != g_handles.end(); ++it) { it->second->close(); delete it->second; }
    g_handles.clear();
    g_started = false;
    std::printf("[MANAGER] WFSCleanUp -> subsystem shut down\n");
    return WFS_SUCCESS;
}

/* ---- dynamic Service Provider loading (real DLLs, like Windows XFS) --------
 * The registry names a provider class; here we look for a per-class SP DLL
 * (class "CDM" -> cdm_sp.so / cdm_sp.dll), LoadLibrary/dlopen it, and resolve
 * its exported CreateProvider(). Returns null (fall back to built-in) if the
 * DLL isn't present/loadable, so the lab always runs.                         */
typedef ServiceProvider* (*CreateProviderFn)();
static ServiceProvider* loadProviderFromDll(const std::string& cls) {
    std::string base;
    for (size_t i = 0; i < cls.size(); ++i) { char c = cls[i]; base += (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
#ifdef _WIN32
    std::string name = base + "_sp.dll";
#else
    std::string name = base + "_sp.so";
#endif
    std::vector<std::string> paths;
    const char* dir = std::getenv("LAB_SP_DIR");
    if (dir && *dir) paths.push_back(std::string(dir) + "/" + name);
    paths.push_back("./" + name);
    paths.push_back(name);
    for (size_t i = 0; i < paths.size(); ++i) {
#ifdef _WIN32
        HMODULE hm = LoadLibraryA(paths[i].c_str());
        if (!hm) continue;
        CreateProviderFn f = (CreateProviderFn)GetProcAddress(hm, "CreateProvider");
#else
        void* hm = dlopen(paths[i].c_str(), RTLD_NOW | RTLD_GLOBAL);
        if (!hm) continue;
        CreateProviderFn f = (CreateProviderFn)dlsym(hm, "CreateProvider");
#endif
        if (!f) continue;
        std::printf("[MANAGER] loaded SP DLL '%s' for class %s (dynamic LoadLibrary/dlopen)\n",
                    name.c_str(), cls.c_str());
        return f();
    }
    return 0;   /* no DLL -> built-in provider */
}

extern "C" HRESULT WFSOpen(LPCSTR lpszLogicalName, HAPP /*hApp*/, LPCSTR /*lpszAppID*/,
                           DWORD /*dwTraceLevel*/, DWORD /*dwTimeOut*/,
                           DWORD /*dwSrvcVersionsRequired*/,
                           LPWFSVERSION lpSrvcVersion, LPWFSVERSION /*lpSPIVersion*/,
                           LPHSERVICE lphService) {
    if (!g_started) return WFS_ERR_NOT_STARTED;
    if (!lpszLogicalName || !lphService) return WFS_ERR_INVALID_POINTER;

    /* 1) registry lookup: logical name -> provider class */
    std::map<std::string, std::string>::iterator it = g_registry.find(lpszLogicalName);
    if (it == g_registry.end()) {
        std::printf("[MANAGER] WFSOpen('%s') -> SERVICE_NOT_FOUND\n", lpszLogicalName);
        return WFS_ERR_SERVICE_NOT_FOUND;
    }

    /* 2) instantiate the SP: try a REAL SP DLL first (like Windows XFS, which
     *    LoadLibrary's the registry-named provider DLL and calls its entry
     *    point), then fall back to the built-in providers. */
    ServiceProvider* sp = loadProviderFromDll(it->second);
    if (!sp) sp = CreateServiceProvider(it->second);
    if (!sp) return WFS_ERR_SERVICE_NOT_FOUND;
    HRESULT hr = sp->open();
    if (hr != WFS_SUCCESS) { delete sp; return hr; }

    /* 3) allocate a handle and remember the SP */
    HSERVICE h = g_nextHandle++;
    g_handles[h] = sp;
    *lphService = h;
    if (lpSrvcVersion) std::strncpy(lpSrvcVersion->szDescription, sp->deviceClass(), 255);
    XfsLog("[XFS] WFSOpen('%s') -> class %s, hService=%u\n",
           lpszLogicalName, it->second.c_str(), (unsigned)h);
    return WFS_SUCCESS;
}

extern "C" HRESULT WFSClose(HSERVICE hService) {
    std::map<HSERVICE, ServiceProvider*>::iterator it = g_handles.find(hService);
    if (it == g_handles.end()) return WFS_ERR_INVALID_HSERVICE;
    it->second->close();
    delete it->second;
    g_handles.erase(it);
    std::printf("[MANAGER] WFSClose(hService=%u)\n", (unsigned)hService);
    return WFS_SUCCESS;
}

extern "C" HRESULT WFSGetInfo(HSERVICE hService, DWORD dwCategory, LPVOID lpQueryDetails,
                              DWORD /*dwTimeOut*/, LPWFSRESULT* lppResult) {
    if (!lppResult) return WFS_ERR_INVALID_POINTER;
    std::map<HSERVICE, ServiceProvider*>::iterator it = g_handles.find(hService);
    if (it == g_handles.end()) return WFS_ERR_INVALID_HSERVICE;
    XfsLog("[XFS] >> WFSGetInfo   hService=%u category=%lu (%s)\n",
           (unsigned)hService, (unsigned long)dwCategory, it->second->deviceClass());
    std::lock_guard<std::mutex> lk(g_execMutex);
    HRESULT hr = it->second->getInfo(hService, dwCategory, lpQueryDetails, lppResult);
    XfsLog("[XFS] << WFSGetInfo   category=%lu -> hResult=%ld\n", (unsigned long)dwCategory, (long)hr);
    return hr;
}

extern "C" HRESULT WFSExecute(HSERVICE hService, DWORD dwCommand, LPVOID lpCmdData,
                              DWORD /*dwTimeOut*/, LPWFSRESULT* lppResult) {
    if (!lppResult) return WFS_ERR_INVALID_POINTER;
    std::map<HSERVICE, ServiceProvider*>::iterator it = g_handles.find(hService);
    if (it == g_handles.end()) return WFS_ERR_INVALID_HSERVICE;
    XfsLog("[XFS] >> WFSExecute   hService=%u command=%lu (%s)\n",
           (unsigned)hService, (unsigned long)dwCommand, it->second->deviceClass());
    std::lock_guard<std::mutex> lk(g_execMutex);
    HRESULT hr = it->second->execute(hService, dwCommand, lpCmdData, lppResult);
    XfsLog("[XFS] << WFSExecute   command=%lu -> hResult=%ld\n", (unsigned long)dwCommand, (long)hr);
    return hr;
}

extern "C" HRESULT WFSFreeResult(LPWFSRESULT lpResult) {
    return WFMFreeBuffer(lpResult);   /* frees payload + arrays via the chain */
}

/* =====================  Async / event / lock model  ==================== *
 * Real XFS posts completions/events as Windows messages to an HWND; the app
 * drains them with GetMessage. Here a WFSHWND is a thread-safe queue and
 * WfsGetMessage drains it — same semantics, portable. Async commands run on a
 * worker thread and post a WFS_EXECUTE_COMPLETE when done.                     */

/* ---- portable window (event sink) ---- */
struct _wfs_window {
    std::mutex m;
    std::condition_variable cv;
    std::queue<WFSMSG> q;
};

extern "C" WFSHWND WfsCreateWindow(void) { return new _wfs_window(); }
extern "C" void    WfsDestroyWindow(WFSHWND hWnd) { delete hWnd; }

static void postToWindow(WFSHWND hWnd, const WFSMSG& msg) {
    if (!hWnd) return;
    { std::lock_guard<std::mutex> lk(hWnd->m); hWnd->q.push(msg); }
    hWnd->cv.notify_one();
}

extern "C" BOOL WfsGetMessage(WFSHWND hWnd, LPWFSMSG lpMsg, DWORD dwTimeoutMs) {
    if (!hWnd || !lpMsg) return FALSE;
    std::unique_lock<std::mutex> lk(hWnd->m);
    if (!hWnd->cv.wait_for(lk, std::chrono::milliseconds(dwTimeoutMs),
                           [&]{ return !hWnd->q.empty(); }))
        return FALSE;
    *lpMsg = hWnd->q.front();
    hWnd->q.pop();
    return TRUE;
}

/* ---- event registration ---- */
static std::mutex g_regMutex;
static std::map<std::pair<HSERVICE, DWORD>, std::set<WFSHWND> > g_reg;
static const DWORD kClasses[4] = { WFS_SERVICE_EVENTS, WFS_USER_EVENTS,
                                   WFS_SYSTEM_EVENTS, WFS_EXECUTE_EVENTS };

extern "C" HRESULT WFSRegister(HSERVICE hService, DWORD dwEventClass, WFSHWND hWndReg) {
    if (!hWndReg) return WFS_ERR_INVALID_POINTER;
    if (g_handles.find(hService) == g_handles.end()) return WFS_ERR_INVALID_HSERVICE;
    std::lock_guard<std::mutex> lk(g_regMutex);
    for (int i = 0; i < 4; ++i)
        if (dwEventClass & kClasses[i]) g_reg[std::make_pair(hService, kClasses[i])].insert(hWndReg);
    return WFS_SUCCESS;
}

extern "C" HRESULT WFSDeregister(HSERVICE hService, DWORD dwEventClass, WFSHWND hWndReg) {
    std::lock_guard<std::mutex> lk(g_regMutex);
    for (int i = 0; i < 4; ++i)
        if (dwEventClass & kClasses[i]) {
            std::map<std::pair<HSERVICE,DWORD>, std::set<WFSHWND> >::iterator it =
                g_reg.find(std::make_pair(hService, kClasses[i]));
            if (it != g_reg.end()) { if (hWndReg) it->second.erase(hWndReg); else it->second.clear(); }
        }
    return WFS_SUCCESS;
}

/* SPs call this to raise events; the Manager fans out to registered windows. */
void ManagerPostEvent(HSERVICE hService, DWORD eventClass, DWORD eventId,
                      const void* payload, unsigned long size) {
    DWORD msgCode = (eventClass == WFS_SERVICE_EVENTS) ? WFS_SERVICE_EVENT
                  : (eventClass == WFS_USER_EVENTS)    ? WFS_USER_EVENT
                  : (eventClass == WFS_SYSTEM_EVENTS)  ? WFS_SYSTEM_EVENT
                  :                                      WFS_EXECUTE_EVENT;
    std::vector<WFSHWND> targets;
    {
        std::lock_guard<std::mutex> lk(g_regMutex);
        std::map<std::pair<HSERVICE,DWORD>, std::set<WFSHWND> >::iterator it =
            g_reg.find(std::make_pair(hService, eventClass));
        if (it != g_reg.end()) targets.assign(it->second.begin(), it->second.end());
    }
    for (size_t i = 0; i < targets.size(); ++i) {
        LPWFSRESULT res = NULL;
        void* buf = NewResult(&res, hService, WFS_SUCCESS, 0, (ULONG)size);
        if (!res) continue;
        if (size && payload && buf) std::memcpy(buf, payload, size);
        res->u.dwEventID = eventId;                 /* union: event id in place of cmd code */
        WFSMSG msg; msg.message = msgCode; msg.hService = hService; msg.RequestID = 0; msg.lpResult = res;
        postToWindow(targets[i], msg);
    }
}

/* ---- locking (exclusive access arbitration) ---- */
static std::mutex g_lockMutex;
static std::set<HSERVICE> g_locked;

extern "C" HRESULT WFSLock(HSERVICE hService, DWORD /*dwTimeOut*/, LPWFSRESULT* lppResult) {
    if (g_handles.find(hService) == g_handles.end()) return WFS_ERR_INVALID_HSERVICE;
    {
        std::lock_guard<std::mutex> lk(g_lockMutex);
        if (g_locked.count(hService)) return WFS_ERR_LOCKED;    /* already held */
        g_locked.insert(hService);
    }
    if (lppResult) { LPWFSRESULT res; NewResult(&res, hService, WFS_SUCCESS, 0, 0); *lppResult = res; }
    return WFS_SUCCESS;
}

extern "C" HRESULT WFSUnlock(HSERVICE hService) {
    std::lock_guard<std::mutex> lk(g_lockMutex);
    g_locked.erase(hService);
    return WFS_SUCCESS;
}

/* ---- async execute + cancel ---- */
static std::mutex g_reqMutex;
static REQUESTID  g_nextReq = 1;
static std::map<REQUESTID, bool> g_canceled;

extern "C" HRESULT WFSAsyncExecute(HSERVICE hService, DWORD dwCommand, LPVOID lpCmdData,
                                   WFSHWND hWnd, DWORD /*dwTimeOut*/, REQUESTID* lpRequestID) {
    if (!hWnd || !lpRequestID) return WFS_ERR_INVALID_POINTER;
    std::map<HSERVICE, ServiceProvider*>::iterator it = g_handles.find(hService);
    if (it == g_handles.end()) return WFS_ERR_INVALID_HSERVICE;
    ServiceProvider* sp = it->second;

    REQUESTID rid;
    { std::lock_guard<std::mutex> lk(g_reqMutex); rid = g_nextReq++; g_canceled[rid] = false; }
    *lpRequestID = rid;

    /* Caller must keep lpCmdData valid until the completion arrives. The worker
     * is tracked (not detached) so WFSCleanUp can join it before teardown. */
    std::thread th([sp, hService, dwCommand, lpCmdData, hWnd, rid]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));   /* device latency */
        bool canceled;
        { std::lock_guard<std::mutex> lk(g_reqMutex); canceled = g_canceled[rid]; }
        LPWFSRESULT res = NULL;
        if (canceled) {
            NewResult(&res, hService, WFS_ERR_CANCELED, dwCommand, 0);
        } else {
            std::lock_guard<std::mutex> lk(g_execMutex);
            sp->execute(hService, dwCommand, lpCmdData, &res);      /* may post events */
        }
        if (res) res->RequestID = rid;
        WFSMSG msg; msg.message = WFS_EXECUTE_COMPLETE; msg.hService = hService;
        msg.RequestID = rid; msg.lpResult = res;
        postToWindow(hWnd, msg);
        { std::lock_guard<std::mutex> lk(g_reqMutex); g_canceled.erase(rid); }
    });
    { std::lock_guard<std::mutex> lk(g_workersMutex); g_workers.push_back(std::move(th)); }
    return WFS_SUCCESS;
}

extern "C" HRESULT WFSCancelAsyncRequest(HSERVICE /*hService*/, REQUESTID RequestID) {
    std::lock_guard<std::mutex> lk(g_reqMutex);
    std::map<REQUESTID, bool>::iterator it = g_canceled.find(RequestID);
    if (it == g_canceled.end()) return WFS_ERR_INTERNAL_ERROR;   /* unknown / already done */
    it->second = true;
    return WFS_SUCCESS;
}
