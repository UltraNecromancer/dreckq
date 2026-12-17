/*
 * acquirer_switch.cpp — the transaction switch (Phase 2: a real network node)
 * ---------------------------------------------------------------------------
 * Beyond translate+route (Phase 1), the switch now behaves like a real acquirer:
 *
 *   - BIN ROUTING: routes each transaction to a different issuer by PAN prefix
 *     (switch.conf [ROUTING], longest-prefix match).
 *   - NETWORK MANAGEMENT: signs on to each issuer at startup (0800/0810) and
 *     tracks which links are up; supports an echo test.
 *   - STAND-IN (STIP): if the routed issuer is unreachable, the switch may
 *     authorize on its own up to a configured limit, and owes the issuer an
 *     advice later (counted here).
 *   - SETTLEMENT: keeps running batch totals; OP=SETTLEMENT returns and resets
 *     them (a day-end cutover).
 *
 * Still closed-loop; the terminal leg is the simple lab protocol, not NDC/DDC.
 */
#include "iso8583.h"
#include "net.h"
#include "hsm.h"
#include "hostlog.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <fstream>
#include <thread>
#include <mutex>

/* ------------------------------ config ---------------------------------- */
struct Route { std::string bin, host; int port; };
static std::vector<Route> g_routes;
static std::string        g_defHost = "127.0.0.1";
static int                g_defPort = 9100;
static long               g_stipLimit = 20000;      /* cents */
static std::set<std::string> g_downIssuers;         /* "host:port" that failed sign-on */
static int                g_stan = 0;

/* batch (settlement) totals + a mutex guarding STAN, batch, and the audit log */
static long g_apprCnt = 0, g_apprAmt = 0, g_revCnt = 0, g_revAmt = 0, g_stipCnt = 0;
static std::mutex g_mtx;

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static void loadConfig() {
    const char* paths[] = { "switch.conf", "../switch.conf", "switch_sim/switch.conf",
                            "../switch_sim/switch.conf" };
    std::ifstream in;
    for (int i = 0; i < 4; ++i) { in.open(paths[i]); if (in.is_open()) break; }
    if (!in.is_open()) { HostLog("[SWITCH] no switch.conf; using defaults\n"); return; }
    std::string line, section;
    while (std::getline(in, line)) {
        size_t c = line.find('#'); if (c != std::string::npos) line = line.substr(0, c);
        line = trim(line);
        if (line.empty()) continue;
        if (line[0] == '[') { section = line.substr(1, line.find(']') - 1); continue; }
        size_t eq = line.find('='); if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        if (section == "DEFAULT" && key == "issuer") {
            size_t col = val.find(':');
            g_defHost = val.substr(0, col); g_defPort = std::atoi(val.c_str() + col + 1);
        } else if (section == "ROUTING") {
            size_t col = val.find(':');
            Route r; r.bin = key; r.host = val.substr(0, col); r.port = std::atoi(val.c_str() + col + 1);
            g_routes.push_back(r);
        } else if (section == "STIP" && key == "limit_cents") {
            g_stipLimit = std::atol(val.c_str());
        }
    }
    HostLog("[SWITCH] loaded %zu routes, STIP limit %ld cents\n", g_routes.size(), g_stipLimit);
}

/* longest-prefix BIN match -> (host,port); default route otherwise. */
static void routeFor(const std::string& pan, std::string& host, int& port) {
    size_t best = 0; host = g_defHost; port = g_defPort;
    for (size_t i = 0; i < g_routes.size(); ++i) {
        const std::string& b = g_routes[i].bin;
        if (pan.compare(0, b.size(), b) == 0 && b.size() > best) {
            best = b.size(); host = g_routes[i].host; port = g_routes[i].port;
        }
    }
}

/* ------------------------------ helpers --------------------------------- */
static std::map<std::string, std::string> parseKv(const std::string& s) {
    std::map<std::string, std::string> kv; size_t i = 0;
    while (i < s.size()) {
        size_t semi = s.find(';', i);
        std::string pair = s.substr(i, semi == std::string::npos ? std::string::npos : semi - i);
        size_t eq = pair.find('=');
        if (eq != std::string::npos) kv[pair.substr(0, eq)] = pair.substr(eq + 1);
        if (semi == std::string::npos) break;
        i = semi + 1;
    }
    return kv;
}
static std::string nextStan() {
    std::lock_guard<std::mutex> lk(g_mtx);
    char b[8]; std::snprintf(b, sizeof(b), "%06d", (g_stan = (g_stan + 1) % 1000000)); return b;
}
static std::string makeRrn()  { char b[16]; std::snprintf(b, sizeof(b), "%012ld", (long)std::time(0) % 1000000000000L); return b; }
static void localtimeSafe(const time_t* t, struct tm* out) {   /* thread-safe, portable */
#ifdef _WIN32
    localtime_s(out, t);
#else
    localtime_r(t, out);
#endif
}
static std::string localTime6() {
    time_t t = std::time(0); struct tm tmv; localtimeSafe(&t, &tmv);
    char b[8]; std::snprintf(b, sizeof(b), "%02d%02d%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec); return b;
}

static void macSign(IsoMessage& m) { m.unset(64); m.set(64, hsm::macGenerate(m.pack())); }
static bool macCheck(IsoMessage& m) {
    if (!m.has(64)) return false;
    std::string mac = m.get(64); m.unset(64);
    return hsm::macVerify(m.pack(), mac);
}

static const char* rcText(const std::string& rc) {
    if (rc == "00") return "approved";
    if (rc == "14") return "invalid card";
    if (rc == "51") return "insufficient funds";
    if (rc == "55") return "incorrect PIN";
    if (rc == "12") return "invalid transaction";
    if (rc == "A1") return "MAC failure";
    if (rc == "N7") return "declined (stand-in limit)";
    return "declined";
}

/* ------------------------------ ISO builders ---------------------------- */
static IsoMessage buildAuthRequest(const std::map<std::string, std::string>& t,
                                   const std::string& stan, const std::string& rrn,
                                   const std::string& procCode) {
    IsoMessage m("0200");
    std::map<std::string, std::string>::const_iterator f;
    if ((f = t.find("PAN")) != t.end())     m.set(2, f->second);
    m.set(3, procCode);
    long amt = 0;
    if ((f = t.find("AMOUNT")) != t.end())   amt = std::strtol(f->second.c_str(), 0, 10);
    m.setNum(4, amt);
    m.set(11, stan); m.set(12, localTime6()); m.set(24, "200"); m.set(32, "123456");
    if ((f = t.find("TRACK2")) != t.end())   m.set(35, f->second);
    m.set(37, rrn);
    if ((f = t.find("TERMINAL")) != t.end())  m.set(41, f->second);
    m.set(42, "ACQ-SWITCH-0001");
    if ((f = t.find("CURRENCY")) != t.end())  m.set(49, f->second); else m.set(49, "840");
    /* PIN block: translate terminal key (TPK) -> zone key (ZPK) in the HSM */
    if ((f = t.find("PINBLOCK")) != t.end())
        m.set(52, f->second.size() == 32 ? hsm::translatePinBlock(f->second, "TPK", "ZPK") : f->second);
    /* new PIN block (PIN change) -> F53, also TPK->ZPK translated */
    if ((f = t.find("NEWPINBLOCK")) != t.end())
        m.set(53, f->second.size() == 32 ? hsm::translatePinBlock(f->second, "TPK", "ZPK") : f->second);
    /* transfer target account -> F103 */
    if ((f = t.find("TOPAN")) != t.end())     m.set(103, f->second);
    /* cardless one-time code -> F48 */
    if ((f = t.find("CODE")) != t.end())      m.set(48, f->second);
    /* EMV chip: carry the cryptogram data to the issuer in F55 (ICC data) */
    if ((f = t.find("ARQC")) != t.end()) {
        std::map<std::string, std::string>::const_iterator a = t.find("ATC"), u = t.find("UN");
        std::string f55 = "ARQC=" + f->second;
        if (a != t.end()) f55 += ";ATC=" + a->second;
        if (u != t.end()) f55 += ";UN=" + u->second;
        m.set(55, f55);
    }
    return m;
}
static IsoMessage buildReversalRequest(const std::map<std::string, std::string>& t,
                                       const std::string& stan) {
    IsoMessage m("0400");
    std::map<std::string, std::string>::const_iterator f;
    if ((f = t.find("PAN")) != t.end())     m.set(2, f->second);
    m.set(3, "010000");
    long amt = 0;
    if ((f = t.find("AMOUNT")) != t.end())   amt = std::strtol(f->second.c_str(), 0, 10);
    m.setNum(4, amt);
    m.set(11, stan); m.set(24, "400");
    if ((f = t.find("ORIGRRN")) != t.end())  m.set(37, f->second);
    if ((f = t.find("TERMINAL")) != t.end())  m.set(41, f->second);
    return m;
}
static std::string buildTerminalResponse(const IsoMessage& r, const std::string& rrn) {
    std::string rc = r.get(39);
    std::string out = "RESULT=";
    out += (rc == "00") ? "APPROVED" : "DECLINED";
    out += ";CODE=" + rc + ";RRN=" + rrn;
    if (r.has(38)) out += ";AUTHID=" + r.get(38);
    if (rc == "00" && r.has(54)) { std::string f54 = r.get(54); if (f54.size() >= 20) out += ";BALANCE=" + f54.substr(8, 12); }
    /* relay the issuer's ICC response (ARPC = issuer authentication) to the terminal */
    if (r.has(55)) out += ";" + r.get(55);
    return out;
}
static std::string buildReversalResponse(const IsoMessage& r, const std::string& origRrn) {
    std::string rc = r.get(39);
    return std::string("RESULT=") + (rc == "00" ? "REVERSED" : "REVERSAL_FAILED")
         + ";CODE=" + rc + ";RRN=" + origRrn;
}
/* 0220 completion advice: the ATM confirms it dispensed; resolves the issuer's
 * in-doubt journal entry so a restart won't auto-reverse a good transaction. */
static IsoMessage buildCompletionRequest(const std::map<std::string, std::string>& t,
                                         const std::string& stan) {
    IsoMessage m("0220");
    std::map<std::string, std::string>::const_iterator f;
    if ((f = t.find("PAN")) != t.end())     m.set(2, f->second);
    m.set(3, "010000");
    long amt = 0;
    if ((f = t.find("AMOUNT")) != t.end())   amt = std::strtol(f->second.c_str(), 0, 10);
    m.setNum(4, amt);
    m.set(11, stan);
    if ((f = t.find("ORIGRRN")) != t.end())  m.set(37, f->second);
    if ((f = t.find("TERMINAL")) != t.end())  m.set(41, f->second);
    return m;
}
static std::string buildCompletionResponse(const IsoMessage& r, const std::string& origRrn) {
    std::string rc = r.get(39);
    return std::string("RESULT=") + (rc == "00" ? "COMPLETED" : "COMPLETION_FAILED")
         + ";CODE=" + rc + ";RRN=" + origRrn;
}

/* thread-safe batch counters + audit log */
static void recordApproval(long amt, bool stip) {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_apprCnt++; g_apprAmt += amt; if (stip) g_stipCnt++;
}
static void recordReversal(long amt) {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_revCnt++; g_revAmt += amt;
}
static void audit(const std::string& terminal, const std::string& pan, long amt,
                  const std::string& result, const std::string& code,
                  const std::string& stan, const std::string& rrn, bool stip) {
    std::string last4 = pan.size() >= 4 ? pan.substr(pan.size() - 4) : pan;
    std::lock_guard<std::mutex> lk(g_mtx);
    std::ofstream o("audit.log", std::ios::app);
    o << (long)std::time(0) << "," << terminal << "," << last4 << "," << amt << ","
      << result << "," << code << "," << stan << "," << rrn << "," << (stip ? 1 : 0) << "\n";
}

/* ------------------------------ issuer link ----------------------------- */
enum SendResult { SR_OK, SR_UNREACHABLE, SR_MACFAIL };
static SendResult sendToIssuer(const std::string& host, int port, IsoMessage& req, IsoMessage& respOut) {
    int fd = tcp_connect(host.c_str(), port);
    if (fd < 0) return SR_UNREACHABLE;
    macSign(req);
    if (!send_framed(fd, req.pack())) { tcp_close(fd); return SR_UNREACHABLE; }
    std::string raw; bool ok = recv_framed(fd, raw);
    tcp_close(fd);
    if (!ok) return SR_UNREACHABLE;
    respOut = IsoMessage::parse(raw);
    return macCheck(respOut) ? SR_OK : SR_MACFAIL;
}

/* network management sign-on to one issuer */
static bool signOn(const std::string& host, int port) {
    IsoMessage m("0800");
    m.set(7, "0000000000"); m.set(11, nextStan()); m.set(70, "001");   /* 001 = sign-on */
    IsoMessage resp;
    return sendToIssuer(host, port, m, resp) == SR_OK && resp.get(39) == "00";
}

/* ------------------------------ per-connection handler ------------------ *
 * Runs on its own thread so many ATMs transact concurrently. Handles the
 * withdrawal / reversal / completion / settlement / echo ops, writes an audit
 * line, and (for completion) confirms the issuer's in-doubt journal entry.      */
static void handleConnection(int atm) {
    std::string termReq;
    while (recv_framed(atm, termReq)) {
        std::map<std::string, std::string> t = parseKv(termReq);
        std::string op = t.count("OP") ? t["OP"] : "WITHDRAWAL";
        long amtCents = t.count("AMOUNT") ? std::strtol(t["AMOUNT"].c_str(), 0, 10) : 0;
        std::string termResp;

        if (op == "SETTLEMENT") {
            std::lock_guard<std::mutex> lk(g_mtx);
            char b[256];
            std::snprintf(b, sizeof(b),
                "RESULT=SETTLEMENT;APPROVED_CNT=%ld;APPROVED_AMT=%ld;REVERSED_CNT=%ld;"
                "REVERSED_AMT=%ld;STIP_CNT=%ld", g_apprCnt, g_apprAmt, g_revCnt, g_revAmt, g_stipCnt);
            termResp = b;
            g_apprCnt = g_apprAmt = g_revCnt = g_revAmt = g_stipCnt = 0;   /* cutover reset */
            send_framed(atm, termResp); continue;
        }
        if (op == "ECHO") {
            IsoMessage m("0800"); m.set(11, nextStan()); m.set(70, "301");
            IsoMessage resp; SendResult sr = sendToIssuer(g_defHost, g_defPort, m, resp);
            termResp = std::string("RESULT=ECHO;LINK=") + (sr == SR_OK ? "UP" : "DOWN");
            send_framed(atm, termResp); continue;
        }

        std::string stan = nextStan(), rrn = makeRrn();
        std::string origRrn = t.count("ORIGRRN") ? t["ORIGRRN"] : rrn;
        bool isRev = (op == "REVERSAL"), isComp = (op == "COMPLETION");
        std::string pan = t.count("PAN") ? t["PAN"] : "";

        std::string host; int iport; routeFor(pan, host, iport);

        /* map the transaction op to an ISO 8583 processing code */
        std::string pc = op == "BALANCE"   ? "310000"
                       : op == "DEPOSIT"    ? "210000"
                       : op == "TRANSFER"   ? "400000"
                       : op == "PINCHANGE"  ? "920000"
                       : op == "ISSUE"      ? "990000"
                       : op == "STAGE"      ? "170000"
                       : op == "CARDLESS"   ? "120000"
                       :                      "010000";   /* WITHDRAWAL */

        IsoMessage req = isRev  ? buildReversalRequest(t, stan)
                       : isComp ? buildCompletionRequest(t, stan)
                       :          buildAuthRequest(t, stan, rrn, pc);
        IsoMessage resp;
        SendResult sr = sendToIssuer(host, iport, req, resp);   /* real connect decides reachability */
        bool stipFlag = false;

        if (sr == SR_OK) {
            std::string f39 = resp.get(39);
            if (isRev)       { termResp = buildReversalResponse(resp, origRrn); if (f39 == "00") recordReversal(amtCents); }
            else if (isComp) { termResp = buildCompletionResponse(resp, origRrn); }
            else if (op == "STAGE") {
                termResp = std::string("RESULT=") + (f39 == "00" ? "STAGED" : "DECLINED")
                         + ";CODE=" + f39 + ";OTP=" + resp.get(48) + ";RRN=" + rrn;
            }
            else if (op == "CARDLESS") {
                termResp = std::string("RESULT=") + (f39 == "00" ? "APPROVED" : "DECLINED") + ";CODE=" + f39 + ";RRN=" + rrn;
                if (f39 == "00") {
                    termResp += ";AMOUNT=" + std::to_string(resp.getNum(4)) + ";PAN=" + resp.get(2);
                    if (resp.has(54)) { std::string f54 = resp.get(54); if (f54.size() >= 20) termResp += ";BALANCE=" + f54.substr(8, 12); }
                    recordApproval(resp.getNum(4), false);
                }
            }
            else             { termResp = buildTerminalResponse(resp, rrn);
                               if (f39 == "00" && op == "WITHDRAWAL") recordApproval(amtCents, false); }  /* only cash counts as dispensed */
        } else if (sr == SR_MACFAIL) {
            termResp = std::string("RESULT=") + (isRev ? "REVERSAL_FAILED" : isComp ? "COMPLETION_FAILED" : "DECLINED")
                     + ";CODE=A1;RRN=" + ((isRev || isComp) ? origRrn : rrn);
        } else {   /* issuer unreachable -> stand-in for auth only */
            if (isRev)       termResp = "RESULT=REVERSAL_FAILED;CODE=91;RRN=" + origRrn;
            else if (isComp) termResp = "RESULT=COMPLETION_FAILED;CODE=91;RRN=" + origRrn;
            else if (op == "WITHDRAWAL" && amtCents > 0 && amtCents <= g_stipLimit) {
                termResp = "RESULT=APPROVED;CODE=00;RRN=" + rrn + ";AUTHID=STIP01;STIP=1";
                recordApproval(amtCents, true); stipFlag = true;
            } else termResp = "RESULT=DECLINED;CODE=91;RRN=" + rrn;   /* issuer down, no stand-in */
        }

        std::map<std::string, std::string> rk = parseKv(termResp);
        HostLog("[SWITCH] %-11s term=%s bin=%s stan=%s -> %s (%s)\n", op.c_str(),
                    t.count("TERMINAL") ? t["TERMINAL"].c_str() : "?",
                    pan.substr(0, 4).c_str(), stan.c_str(),
                    rk.count("RESULT") ? rk["RESULT"].c_str() : "?",
                    rcText(rk.count("CODE") ? rk["CODE"] : "?"));
        std::fflush(stdout);
        audit(t.count("TERMINAL") ? t["TERMINAL"] : "?", pan, amtCents,
              rk.count("RESULT") ? rk["RESULT"] : "?", rk.count("CODE") ? rk["CODE"] : "?",
              stan, rrn, stipFlag || rk.count("STIP"));

        if (!send_framed(atm, termResp)) break;
    }
    tcp_close(atm);
}

/* ------------------------------ main loop ------------------------------- */
int main(int argc, char** argv) {
    int port = (argc > 1) ? std::atoi(argv[1]) : 9000;
    HostLogOpen("switch.log");                 /* stdout + file */
    loadConfig();

    /* sign on to every distinct issuer endpoint; track link state */
    std::set<std::string> endpoints;
    for (size_t i = 0; i < g_routes.size(); ++i) {
        char k[64]; std::snprintf(k, sizeof(k), "%s:%d", g_routes[i].host.c_str(), g_routes[i].port);
        endpoints.insert(k);
    }
    { char k[64]; std::snprintf(k, sizeof(k), "%s:%d", g_defHost.c_str(), g_defPort); endpoints.insert(k); }
    for (std::set<std::string>::iterator it = endpoints.begin(); it != endpoints.end(); ++it) {
        std::string ep = *it; size_t col = ep.find(':');
        std::string h = ep.substr(0, col); int p = std::atoi(ep.c_str() + col + 1);
        bool up = signOn(h, p);
        if (!up) g_downIssuers.insert(ep);
        HostLog("[SWITCH] sign-on %s -> %s\n", ep.c_str(), up ? "UP" : "DOWN (stand-in armed)");
    }

    int lfd = tcp_listen(port);
    if (lfd < 0) { std::fprintf(stderr, "[SWITCH] cannot listen on %d\n", port); return 1; }
    HostLog("[SWITCH] acquirer switch up on 127.0.0.1:%d\n", port);
    std::fflush(stdout);

    while (true) {
        int atm = tcp_accept(lfd);
        if (atm < 0) continue;
        std::thread(handleConnection, atm).detach();   /* concurrent: one ATM per thread */
    }
    return 0;
}
