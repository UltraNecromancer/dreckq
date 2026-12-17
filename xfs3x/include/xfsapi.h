// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * xfsapi.h — CEN/XFS 3.x core API (teaching reconstruction)
 * ---------------------------------------------------------------------------
 * A portable, clean-room model of the WOSA/XFS 3.x application interface, built
 * from the public CEN/XFS specification. It mirrors the real xfsapi.h shapes so
 * that client code you write here reads almost exactly like real XFS code.
 *
 * The real header ships in a vendor/CEN SDK and is Windows-only. This one
 * compiles on Linux and Windows so you can study the model anywhere. Where a
 * value or struct is simplified, it's marked // SIMPLIFIED.
 *
 * The pieces modeled:
 *   - Basic Windows-ish types (portable stand-ins off-Windows).
 *   - WFSRESULT, WFSVERSION, handles.
 *   - Completion/error codes (WFS_SUCCESS, WFS_ERR_*).
 *   - The application API: WFSStartUp/WFSOpen/WFSGetInfo/WFSExecute/...
 *   - The XFS memory API: WFMAllocateBuffer/WFMAllocateMore/WFMFreeBuffer,
 *     which is how Service Providers hand back freeable result buffers.
 */
#ifndef XFS_XFSAPI_H
#define XFS_XFSAPI_H

#ifdef _WIN32
  #include <windows.h>
#else
  #include <cstdint>
  typedef uint32_t     DWORD;
  typedef uint16_t     WORD;
  typedef uint16_t     USHORT;
  typedef uint32_t     ULONG;
  typedef uint8_t      BYTE;
  typedef int32_t      LONG;
  typedef int32_t      BOOL;
  typedef char*        LPSTR;
  typedef const char*  LPCSTR;
  typedef void*        LPVOID;
  typedef int32_t      HRESULT;
  typedef struct _systemtime {
      WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
  } SYSTEMTIME;
  #ifndef TRUE
    #define TRUE 1
    #define FALSE 0
  #endif
#endif

/* ---- XFS-specific handle & id types ------------------------------------- */
typedef unsigned short HSERVICE;      /* a service handle from WFSOpen        */
typedef unsigned short HPROVIDER;
typedef unsigned long  HAPP;          /* application handle                   */
typedef unsigned long  REQUESTID;     /* async request id                     */
typedef HSERVICE*      LPHSERVICE;

/* ---- version negotiation ------------------------------------------------- */
typedef struct _wfsversion {
    WORD wVersion;                    /* version to be used                   */
    WORD wLowVersion;                 /* lowest supported                     */
    WORD wHighVersion;                /* highest supported                    */
    char szDescription[256];
    char szSystemStatus[256];
} WFSVERSION, *LPWFSVERSION;

/* ---- the universal result structure ------------------------------------- *
 * Every WFSGetInfo/WFSExecute returns one of these. lpBuffer points at a
 * command-specific payload (e.g. LPWFSCDMSTATUS). The whole thing is freed with
 * WFSFreeResult, which frees the payload too (see the WFM* allocator below).  */
typedef struct _wfs_result {
    REQUESTID  RequestID;
    HSERVICE   hService;
    SYSTEMTIME tsTimestamp;
    HRESULT    hResult;               /* WFS_SUCCESS or a WFS_ERR_* code       */
    union {
        DWORD dwCommandCode;          /* for WFSExecute completions            */
        DWORD dwEventID;              /* for event notifications               */
    } u;
    LPVOID     lpBuffer;              /* command-specific payload              */
} WFSRESULT, *LPWFSRESULT;

/* ---- completion / error codes (representative subset) -------------------- *
 * Real values live in the spec's xfsapi.h; these teach the pattern: 0 == ok,
 * negative == error, with generic (WFS_ERR_*) and per-class error ranges.     */
#define WFS_SUCCESS                 (0)
#define WFS_ERR_ALREADY_STARTED     (-1)
#define WFS_ERR_NOT_STARTED         (-3)
#define WFS_ERR_INVALID_HSERVICE    (-4)
#define WFS_ERR_INVALID_POINTER     (-5)
#define WFS_ERR_INTERNAL_ERROR      (-7)
#define WFS_ERR_SERVICE_NOT_FOUND   (-9)
#define WFS_ERR_TIMEOUT             (-13)
#define WFS_ERR_UNSUPP_COMMAND      (-15)
#define WFS_ERR_UNSUPP_CATEGORY     (-16)
#define WFS_ERR_INVALID_DATA        (-17)

#define WFS_ERR_LOCKED              (-19)
#define WFS_ERR_CANCELED            (-20)

/* ---- memory allocation flags -------------------------------------------- */
#define WFS_MEM_SHARE     (1)
#define WFS_MEM_ZEROINIT  (2)

/* ---- asynchronous / event model ---------------------------------------- *
 * Real XFS delivers async completions and unsolicited events as Windows
 * messages posted to an HWND, retrieved by the app's GetMessage loop. To stay
 * portable, this lab models the window as an event sink (WFSHWND) with a
 * thread-safe message queue, drained by WfsGetMessage. On Windows an SP posts
 * with PostMessage; here we post to the queue. The *semantics* match: the app
 * receives WFS_*_COMPLETE / WFS_*_EVENT messages carrying an LPWFSRESULT.       */

/* event classes for WFSRegister (bitmask) */
#define WFS_SERVICE_EVENTS   (1)
#define WFS_USER_EVENTS      (2)
#define WFS_SYSTEM_EVENTS    (4)
#define WFS_EXECUTE_EVENTS   (8)

/* message codes delivered to the window */
#define WFS_OPEN_COMPLETE     (0x0401)
#define WFS_EXECUTE_COMPLETE  (0x0402)
#define WFS_GETINFO_COMPLETE  (0x0403)
#define WFS_LOCK_COMPLETE     (0x0404)
#define WFS_SERVICE_EVENT     (0x0405)
#define WFS_USER_EVENT        (0x0406)
#define WFS_SYSTEM_EVENT      (0x0407)
#define WFS_EXECUTE_EVENT     (0x0408)

typedef struct _wfs_window* WFSHWND;      /* portable event-sink handle (models HWND) */

typedef struct _wfs_msg {
    DWORD       message;                  /* WFS_EXECUTE_COMPLETE / WFS_USER_EVENT ... */
    HSERVICE    hService;
    REQUESTID   RequestID;                /* for command completions */
    LPWFSRESULT lpResult;                 /* app frees with WFSFreeResult */
} WFSMSG, *LPWFSMSG;

#ifdef __cplusplus
extern "C" {
#endif

/* =====================  Application API (WFS*)  ========================== */

/* Start/stop the XFS subsystem for this application. */
HRESULT WFSStartUp(DWORD dwVersionsRequired, LPWFSVERSION lpWFSVersion);
HRESULT WFSCleanUp(void);

/* Open/close a session with a logical service (e.g. "CurrencyDispenser1"). */
HRESULT WFSOpen(LPCSTR lpszLogicalName, HAPP hApp, LPCSTR lpszAppID,
                DWORD dwTraceLevel, DWORD dwTimeOut,
                DWORD dwSrvcVersionsRequired,
                LPWFSVERSION lpSrvcVersion, LPWFSVERSION lpSPIVersion,
                LPHSERVICE lphService);
HRESULT WFSClose(HSERVICE hService);

/* Query information (status, capabilities, cash units, ...). Synchronous. */
HRESULT WFSGetInfo(HSERVICE hService, DWORD dwCategory, LPVOID lpQueryDetails,
                   DWORD dwTimeOut, LPWFSRESULT* lppResult);

/* Execute a device command (dispense, present, read card, ...). Synchronous. */
HRESULT WFSExecute(HSERVICE hService, DWORD dwCommand, LPVOID lpCmdData,
                   DWORD dwTimeOut, LPWFSRESULT* lppResult);

/* Free a WFSRESULT returned by WFSGetInfo/WFSExecute. */
HRESULT WFSFreeResult(LPWFSRESULT lpResult);

/* =====================  Memory API (WFM*)  ============================== *
 * Service Providers build result buffers with these. WFMAllocateBuffer makes a
 * "root"; WFMAllocateMore links child allocations to that root; freeing the
 * root frees the whole chain. This is exactly how XFS avoids leaking the nested
 * arrays inside a result. (Faithful to the real WFM memory model.)            */
HRESULT WFMAllocateBuffer(ULONG ulSize, ULONG ulFlags, LPVOID* lppvData);
HRESULT WFMAllocateMore(ULONG ulSize, LPVOID lpvOriginal, LPVOID* lppvData);
HRESULT WFMFreeBuffer(LPVOID lpvData);

/* =====================  Async / event / lock API  ====================== */

/* Execute a command asynchronously: returns immediately with a RequestID; the
 * completion arrives later as a WFS_EXECUTE_COMPLETE message on hWnd. */
HRESULT WFSAsyncExecute(HSERVICE hService, DWORD dwCommand, LPVOID lpCmdData,
                        WFSHWND hWnd, DWORD dwTimeOut, REQUESTID* lpRequestID);

/* Subscribe/unsubscribe hWnd to a service's event classes (bitmask). */
HRESULT WFSRegister(HSERVICE hService, DWORD dwEventClass, WFSHWND hWndReg);
HRESULT WFSDeregister(HSERVICE hService, DWORD dwEventClass, WFSHWND hWndReg);

/* Exclusive access arbitration. */
HRESULT WFSLock(HSERVICE hService, DWORD dwTimeOut, LPWFSRESULT* lppResult);
HRESULT WFSUnlock(HSERVICE hService);

/* Cancel a pending async request (delivers a WFS_ERR_CANCELED completion). */
HRESULT WFSCancelAsyncRequest(HSERVICE hService, REQUESTID RequestID);

/* --- portable window / message loop (the lab's stand-in for the Win32 loop) --- */
WFSHWND WfsCreateWindow(void);
void    WfsDestroyWindow(WFSHWND hWnd);
BOOL    WfsGetMessage(WFSHWND hWnd, LPWFSMSG lpMsg, DWORD dwTimeoutMs);

#ifdef __cplusplus
}
#endif
#endif /* XFS_XFSAPI_H */
