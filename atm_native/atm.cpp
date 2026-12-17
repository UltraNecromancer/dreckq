// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * atm.cpp — a native C++ ATM application (replaces the Python atm_app entirely).
 * ---------------------------------------------------------------------------
 * One executable that ties BOTH halves together, the way a real terminal app does:
 *
 *   DEVICE side  (XFS 3.x, via the xfs3x DLL):
 *       card reader (IDC), PIN pad (PIN), cash dispenser (CDM), sensors (SIU)
 *   HOST side    (the acquirer switch, via TCP):
 *       authorize -> dispense only on APPROVE -> completion advice, or reversal
 *
 * This is where cassettes (physical notes, in the CDM SP) and account balances
 * (money, in the issuer) meet: the app asks the host "may I give $X?", and only
 * if approved does it tell the dispenser to move notes out of the cassettes.
 *
 * No Python anywhere. Links the XFS DLL + the crypto/net sources.
 *
 * Usage:  atm <amount> [pan] [pin] [terminal] [switchHost] [switchPort]
 *   e.g.  atm 80 4000000000000000 1234 ATM-CPP-01
 */
#include "xfsapi.h"
#include "xfs_cdm.h"
#include "xfs_idc.h"
#include "xfs_pin.h"
#include "xfs_siu.h"
#include "net.h"
#include "hsm.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

/* ---- tiny switch (host) client over the lab terminal protocol ---- */
static std::string field(const std::string& s, const std::string& key) {
    size_t p = s.find(key + "=");
    if (p == std::string::npos) return "";
    p += key.size() + 1;
    size_t e = s.find(';', p);
    return s.substr(p, e == std::string::npos ? std::string::npos : e - p);
}
static std::string switchTxn(const std::string& host, int port, const std::string& req) {
    int fd = tcp_connect(host.c_str(), port);
    if (fd < 0) return "";
    send_framed(fd, req);
    std::string resp;
    if (!recv_framed(fd, resp)) resp.clear();
    tcp_close(fd);
    return resp;
}

static HSERVICE openSvc(const char* name) {
    HSERVICE h = 0;
    if (WFSOpen(name, 0, "atm-cpp", 0, 0, 0x00030303, NULL, NULL, &h) != WFS_SUCCESS) {
        std::printf("[ATM] cannot open %s\n", name);
        return 0;
    }
    return h;
}

int main(int argc, char** argv) {
    long   amount = (argc > 1) ? std::atol(argv[1]) : 80;         /* dollars      */
    std::string pan  = (argc > 2) ? argv[2] : "4000000000000000";
    std::string pin  = (argc > 3) ? argv[3] : "1234";
    std::string term = (argc > 4) ? argv[4] : "ATM-CPP-01";
    std::string host = (argc > 5) ? argv[5] : "127.0.0.1";
    int         port = (argc > 6) ? std::atoi(argv[6]) : 9000;
    long   cents  = amount * 100;
    std::string track2 = ";" + pan + "=30091010000000000000?";

    std::printf("\n===============  ATM (native C++)  ===============\n");
    std::printf("  terminal %s   card ...%s   request $%ld\n",
                term.c_str(), pan.substr(pan.size() >= 4 ? pan.size() - 4 : 0).c_str(), amount);

    /* ---- bring up the XFS device layer (via the DLL) ---- */
    WFSVERSION ver; std::memset(&ver, 0, sizeof(ver));
    if (WFSStartUp(0x00030303, &ver) != WFS_SUCCESS) { std::printf("[ATM] XFS start failed\n"); return 1; }
    HSERVICE hCard = openSvc("CardReader1"), hPin = openSvc("PinPad1"),
             hCash = openSvc("CurrencyDispenser1"), hSiu = openSvc("SensorsIndicators1");
    if (!hCard || !hPin || !hCash || !hSiu) { WFSCleanUp(); return 1; }
    LPWFSRESULT r = NULL;

    /* ---- physical security check (SIU) ---- */
    if (WFSGetInfo(hSiu, WFS_INF_SIU_STATUS, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSSIUSTATUS s = (LPWFSSIUSTATUS)r->lpBuffer;
        std::printf("[DEV] SIU: cabinet=%s safe=%s tamper=%s\n",
                    s->fwCabinetDoor ? "OPEN" : "closed", s->fwSafeDoor ? "OPEN" : "closed",
                    s->fwTamper ? "TAMPERED" : "ok");
        bool tamper = s->fwTamper;
        WFSFreeResult(r); r = NULL;
        if (tamper) { std::printf("[ATM] tamper detected — out of service\n"); WFSCleanUp(); return 1; }
    }

    /* ---- read card (IDC device) ---- */
    if (WFSExecute(hCard, WFS_CMD_IDC_READ_RAW_DATA, NULL, 0, &r) == WFS_SUCCESS) {
        std::printf("[DEV] IDC: card read\n");
        WFSFreeResult(r); r = NULL;
    }

    /* ---- capture PIN (PIN device) + form the encrypted PIN block in the EPP/HSM ---- */
    WFSPINGETPIN gp; std::memset(&gp, 0, sizeof(gp)); gp.usMinLen = 4; gp.usMaxLen = 4;
    if (WFSExecute(hPin, WFS_CMD_PIN_GET_PIN, &gp, 0, &r) == WFS_SUCCESS) {
        LPWFSPINENTRY pe = (LPWFSPINENTRY)r->lpBuffer;
        std::printf("[DEV] PIN: %u digits captured (clear PIN stays in the EPP)\n", pe->usDigits);
        WFSFreeResult(r); r = NULL;
    }
    std::string pinblock = hsm::encryptPinBlock(pin, pan, "TPK");   /* real AES block under TPK */

    /* ---- authorize with the host FIRST (real ATMs auth before dispensing) ---- */
    std::string areq = "OP=WITHDRAWAL;PAN=" + pan + ";TRACK2=" + track2 +
                       ";AMOUNT=" + std::to_string(cents) + ";CURRENCY=840;PINBLOCK=" +
                       pinblock + ";TERMINAL=" + term;
    std::string aresp = switchTxn(host, port, areq);
    std::string rrn = field(aresp, "RRN");
    if (field(aresp, "RESULT") != "APPROVED") {
        std::printf("[HOST] declined: code %s\n", field(aresp, "CODE").c_str());
        std::printf("[DEV] IDC: card returned\n");
        WFSExecute(hCard, WFS_CMD_IDC_EJECT_CARD, NULL, 0, &r); if (r) { WFSFreeResult(r); r = NULL; }
        WFSClose(hCard); WFSClose(hPin); WFSClose(hCash); WFSClose(hSiu); WFSCleanUp();
        return 0;
    }
    std::printf("[HOST] approved: authId %s  balance $%ld  rrn %s\n",
                field(aresp, "AUTHID").c_str(), std::atol(field(aresp, "BALANCE").c_str()) / 100, rrn.c_str());

    /* ---- show what's in the cassettes (CDM device) ---- */
    if (WFSGetInfo(hCash, WFS_INF_CDM_CASH_UNIT_INFO, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSCDMCUINFO info = (LPWFSCDMCUINFO)r->lpBuffer;
        for (USHORT i = 0; i < info->usCount; ++i)
            std::printf("[DEV] cassette %u: %s%lu x %lu notes\n", info->lpList[i].usNumber,
                        info->lpList[i].cCurrencyID, (unsigned long)info->lpList[i].ulValue,
                        (unsigned long)info->lpList[i].ulCount);
        WFSFreeResult(r); r = NULL;
    }

    /* ---- dispense from the cassettes (CDM device) ---- */
    WFSCDMDISPENSE dreq; std::memset(&dreq, 0, sizeof(dreq));
    std::strcpy(dreq.cCurrencyID, "USD"); dreq.ulAmount = amount;
    HRESULT hr = WFSExecute(hCash, WFS_CMD_CDM_DISPENSE, &dreq, 0, &r);
    if (hr != WFS_SUCCESS) {
        std::printf("[DEV] CDM dispense FAILED (code %ld) — sending reversal to host\n", (long)hr);
        if (r) { WFSFreeResult(r); r = NULL; }
        std::string rreq = "OP=REVERSAL;PAN=" + pan + ";AMOUNT=" + std::to_string(cents) +
                           ";ORIGRRN=" + rrn + ";TERMINAL=" + term;
        std::string rr = switchTxn(host, port, rreq);
        std::printf("[HOST] %s\n", field(rr, "RESULT").c_str());
    } else {
        LPWFSCDMDENOMINATION d = (LPWFSCDMDENOMINATION)r->lpBuffer;
        std::printf("[DEV] CDM: dispensing $%lu ->", (unsigned long)d->ulAmount);
        for (USHORT i = 0; i < d->usCount; ++i)
            std::printf(" %lux$%lu", (unsigned long)d->lpItems[i].ulCount, (unsigned long)d->lpItems[i].ulValue);
        std::printf("\n");
        WFSFreeResult(r); r = NULL;
        WFSExecute(hCash, WFS_CMD_CDM_PRESENT, NULL, 0, &r); if (r) { WFSFreeResult(r); r = NULL; }
        std::printf("[DEV] CDM: shutter opened — please take your cash\n");
        /* confirm to the host so the issuer resolves its in-doubt journal entry */
        std::string creq = "OP=COMPLETION;PAN=" + pan + ";AMOUNT=" + std::to_string(cents) +
                           ";ORIGRRN=" + rrn + ";TERMINAL=" + term;
        std::string cr = switchTxn(host, port, creq);
        std::printf("[HOST] %s\n", field(cr, "RESULT").c_str());
    }

    std::printf("[DEV] IDC: card returned\n");
    WFSExecute(hCard, WFS_CMD_IDC_EJECT_CARD, NULL, 0, &r); if (r) { WFSFreeResult(r); r = NULL; }
    WFSClose(hCard); WFSClose(hPin); WFSClose(hCash); WFSClose(hSiu);
    WFSCleanUp();
    std::printf("===============  session complete  ===============\n");
    return 0;
}
