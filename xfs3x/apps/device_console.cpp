// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * device_console.cpp — interactive XFS device test harness
 * ---------------------------------------------------------------------------
 * A real ATM app opens the XFS services ONCE at start-up and keeps the handles
 * for the life of the session. This tool does the same, then lets YOU trigger
 * each device and sensor by typing a command — exactly the "put card / enter
 * PIN / take money / trip a sensor" actions a technician uses to bench-test an
 * ATM. Every action goes through the real WFS* API into the simulated Service
 * Providers, and is echoed to the console and to xfs.log.
 *
 *   Build:  (CMake target device_console)   Run:  ./device_console
 *   Scripted:  echo "card
 *               pin
 *               dispense 80
 *               present
 *               tamper
 *               quit" | ./device_console
 */
#include "xfsapi.h"
#include "xfs_idc.h"
#include "xfs_pin.h"
#include "xfs_cdm.h"
#include "xfs_siu.h"
#include "xfs_cim.h"
#include "xfs_ptr.h"
#include "xfs_dep.h"
#include "xfs_cam.h"
#include "labstate.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <sstream>
#include <iostream>

/* run one WFSExecute, report the completion, free the result */
static HRESULT ex(HSERVICE h, DWORD cmd, void* in, const char* what) {
    LPWFSRESULT r = NULL;
    HRESULT hr = WFSExecute(h, cmd, in, 0, &r);
    if (hr != WFS_SUCCESS) std::printf("   -> %s FAILED (hr=%ld)\n", what, (long)hr);
    if (r) WFSFreeResult(r);
    return hr;
}

static void showSensors(HSERVICE hSiu) {
    LPWFSRESULT r = NULL;
    if (WFSGetInfo(hSiu, WFS_INF_SIU_STATUS, NULL, 0, &r) == WFS_SUCCESS && r) {
        LPWFSSIUSTATUS s = (LPWFSSIUSTATUS)r->lpBuffer;
        std::printf("   cabinet=%s  safe=%s  tamper=%s  vandal=%s  opsw=%s  ups=%s\n"
                    "   => %s\n",
            s->fwCabinetDoor ? "OPEN" : "closed",
            s->fwSafeDoor    ? "OPEN" : "closed",
            s->fwTamper      ? "TAMPERED" : "ok",
            s->fwVandalShield? "OPEN" : "closed",
            s->fwOperatorSwitch ? "SUPERVISOR" : "run",
            s->fwUps         ? "ON-BATTERY" : "ok",
            s->szExtra);
        WFSFreeResult(r);
    }
}

static void setSensor(HSERVICE hSiu, WORD idx, WORD state) {
    WFSSIUSETSENSOR s; s.sensor = idx; s.state = state;
    ex(hSiu, WFS_CMD_SIU_SET_SENSOR, &s, "SIU set-sensor");
}

static void help() {
    std::printf(
"\n commands (each drives a real XFS device):\n"
"   card               IDC  - insert & read a card (track2)\n"
"   tap                IDC  - contactless / NFC tap read\n"
"   eject              IDC  - return the card\n"
"   retain             IDC  - capture the card into the bin\n"
"   pin [n]            PIN  - customer enters n PIN digits (default 4)\n"
"   pinblock           PIN  - form the encrypted PIN block for the host\n"
"   cash               CDM  - show cassette levels\n"
"   dispense <amt>     CDM  - stage notes for <amt> dollars\n"
"   present            CDM  - push the cash out (take money)\n"
"   withdraw <amt>     CDM  - dispense + present in one go\n"
"   fault <t>          CDM  - inject a fault: jam|empty|offline|shutter|none\n"
"   selftest           CDM  - run the dispenser firmware self-test\n"
"   refill             CDM  - operator: refill cassettes to capacity\n"
"   cdmstatus          CDM  - firmware/dispenser status line\n"
"   cashin <amt>       CIM  - customer inserts <amt> dollars\n"
"   cashend            CIM  - accept the deposit (show total)\n"
"   deposit            DEP  - take a cheque/envelope\n"
"   print [text]       PTR  - print & cut a receipt\n"
"   photo              CAM  - capture a security image\n"
"   sensors            SIU  - read the physical-security sensors\n"
"   tamper [0|1]       SIU  - trip/clear the tamper sensor (default 1)\n"
"   door [0|1]         SIU  - open/close the safe door (default 1)\n"
"   cabinet [0|1]      SIU  - open/close the cabinet door (default 1)\n"
"   reset              SIU  - return all sensors to secure\n"
"   help               show this list        quit/exit  leave\n\n");
}

int main(void) {
    std::printf("========  XFS 3.x device test console  ========\n");
    WFSVERSION ver; std::memset(&ver, 0, sizeof(ver));
    if (WFSStartUp(0x00030303, &ver) != WFS_SUCCESS) { std::printf("startup failed\n"); return 1; }

    HSERVICE hCard=0, hPin=0, hCash=0, hSiu=0, hCim=0, hPtr=0, hDep=0, hCam=0;
    struct { const char* name; HSERVICE* h; } svc[] = {
        {"CardReader1", &hCard}, {"PinPad1", &hPin}, {"CurrencyDispenser1", &hCash},
        {"SensorsIndicators1", &hSiu}, {"CashAcceptor1", &hCim},
        {"ReceiptPrinter1", &hPtr}, {"Depository1", &hDep}, {"Camera1", &hCam},
    };
    for (auto& s : svc)
        if (WFSOpen(s.name, 0, "device_console", 0, 0, 0x00030303, NULL, NULL, s.h) != WFS_SUCCESS)
            std::printf("[!] could not open %s\n", s.name);

    help();
    bool cashInOpen = false;
    std::string line;
    while (true) {
        std::printf("device> "); std::fflush(stdout);
        if (!std::getline(std::cin, line)) break;
        std::istringstream is(line);
        std::string cmd; is >> cmd;
        if (cmd.empty()) continue;

        if (cmd == "quit" || cmd == "exit") break;
        else if (cmd == "help" || cmd == "?") help();
        else if (cmd == "card") {
            LPWFSRESULT r = NULL;
            if (WFSExecute(hCard, WFS_CMD_IDC_READ_RAW_DATA, NULL, 0, &r) == WFS_SUCCESS && r) {
                LPWFSIDCCARDDATA cd = (LPWFSIDCCARDDATA)r->lpBuffer;
                std::printf("   track2 = %s\n", cd->lpData ? (char*)cd->lpData : "(none)");
                WFSFreeResult(r);
            }
        }
        else if (cmd == "eject") ex(hCard, WFS_CMD_IDC_EJECT_CARD, NULL, "IDC eject");
        else if (cmd == "retain") ex(hCard, WFS_CMD_IDC_RETAIN_CARD, NULL, "IDC retain");
        else if (cmd == "tap") {
            LPWFSRESULT r = NULL;
            if (WFSExecute(hCard, WFS_CMD_IDC_READ_CONTACTLESS, NULL, 0, &r) == WFS_SUCCESS && r) {
                LPWFSIDCCARDDATA cd = (LPWFSIDCCARDDATA)r->lpBuffer;
                std::printf("   contactless track2 = %s\n", cd->lpData ? (char*)cd->lpData : "(none)");
                WFSFreeResult(r);
            }
        }
        else if (cmd == "pin") {
            int n = 4; is >> n;
            WFSPINGETPIN gp; std::memset(&gp, 0, sizeof(gp));
            gp.usMinLen = (USHORT)n; gp.usMaxLen = (USHORT)n;
            LPWFSRESULT r = NULL;
            if (WFSExecute(hPin, WFS_CMD_PIN_GET_PIN, &gp, 0, &r) == WFS_SUCCESS && r) {
                LPWFSPINENTRY pe = (LPWFSPINENTRY)r->lpBuffer;
                std::printf("   %u digits entered (PIN held in the secure module)\n", pe->usDigits);
                WFSFreeResult(r);
            }
        }
        else if (cmd == "pinblock") {
            LPWFSRESULT r = NULL;
            if (WFSExecute(hPin, WFS_CMD_PIN_GET_PINBLOCK, NULL, 0, &r) == WFS_SUCCESS && r) {
                LPWFSPINBLOCK pb = (LPWFSPINBLOCK)r->lpBuffer;
                std::printf("   PIN block: %lu bytes, format %s\n",
                            (unsigned long)pb->ulPinBlockLen, pb->szFormat);
                WFSFreeResult(r);
            }
        }
        else if (cmd == "cash") {
            LPWFSRESULT r = NULL;
            if (WFSGetInfo(hCash, WFS_INF_CDM_CASH_UNIT_INFO, NULL, 0, &r) == WFS_SUCCESS && r) {
                LPWFSCDMCUINFO info = (LPWFSCDMCUINFO)r->lpBuffer;
                for (USHORT i = 0; i < info->usCount; ++i) {
                    LPWFSCDMCASHUNIT u = &info->lpList[i];
                    std::printf("   cassette %u: %s%lu x %lu notes\n",
                        (unsigned)u->usNumber, u->cCurrencyID,
                        (unsigned long)u->ulValue, (unsigned long)u->ulCount);
                }
                WFSFreeResult(r);
            }
        }
        else if (cmd == "dispense" || cmd == "withdraw") {
            unsigned long amt = 0; is >> amt;
            if (!amt) { std::printf("   usage: %s <amount>\n", cmd.c_str()); continue; }
            WFSCDMDISPENSE req; std::memset(&req, 0, sizeof(req));
            std::strcpy(req.cCurrencyID, "USD"); req.ulAmount = amt;
            req.bPresent = (cmd == "withdraw") ? TRUE : FALSE;
            LPWFSRESULT r = NULL;
            HRESULT hr = WFSExecute(hCash, WFS_CMD_CDM_DISPENSE, &req, 0, &r);
            if (hr == WFS_SUCCESS && r) {
                LPWFSCDMDENOMINATION d = (LPWFSCDMDENOMINATION)r->lpBuffer;
                std::printf("   mix for $%lu:", (unsigned long)d->ulAmount);
                for (USHORT i = 0; i < d->usCount; ++i)
                    std::printf(" %lux%s%lu", (unsigned long)d->lpItems[i].ulCount,
                                d->cCurrencyID, (unsigned long)d->lpItems[i].ulValue);
                std::printf("\n");
                WFSFreeResult(r);
            } else { std::printf("   dispense declined (hr=%ld)\n", (long)hr); if (r) WFSFreeResult(r); }
        }
        else if (cmd == "present") ex(hCash, WFS_CMD_CDM_PRESENT, NULL, "CDM present");
        else if (cmd == "selftest") ex(hCash, WFS_CMD_CDM_SELFTEST, NULL, "CDM self-test");
        else if (cmd == "refill")   ex(hCash, WFS_CMD_CDM_REFILL, NULL, "CDM refill (operator)");
        else if (cmd == "cdmstatus") {
            LPWFSRESULT r = NULL;
            if (WFSGetInfo(hCash, WFS_INF_CDM_STATUS, NULL, 0, &r) == WFS_SUCCESS && r) {
                LPWFSCDMSTATUS s = (LPWFSCDMSTATUS)r->lpBuffer;
                std::printf("   %s\n", s->szExtra);
                WFSFreeResult(r);
            }
        }
        else if (cmd == "fault") {
            std::string what; is >> what;
            WFSCDMSETFAULT sf; sf.fault = (WORD)labstate::parseFault(what);
            ex(hCash, WFS_CMD_CDM_SET_FAULT, &sf, "CDM set-fault");
            std::printf("   CDM fault = %s   (now try 'dispense 80'; 'fault none' clears)\n",
                        labstate::faultName(sf.fault).c_str());
        }
        else if (cmd == "cashin") {
            unsigned long amt = 0; is >> amt;
            if (!amt) { std::printf("   usage: cashin <amount>\n"); continue; }
            if (!cashInOpen) { ex(hCim, WFS_CMD_CIM_CASH_IN_START, NULL, "CIM start"); cashInOpen = true; }
            WFSCIMCASHIN in; std::memset(&in, 0, sizeof(in));
            std::strcpy(in.cCurrencyID, "USD"); in.ulAmount = amt;
            ex(hCim, WFS_CMD_CIM_CASH_IN, &in, "CIM cash-in");
        }
        else if (cmd == "cashend") {
            ex(hCim, WFS_CMD_CIM_CASH_IN_END, NULL, "CIM end"); cashInOpen = false;
            LPWFSRESULT r = NULL;
            if (WFSGetInfo(hCim, WFS_INF_CIM_STATUS, NULL, 0, &r) == WFS_SUCCESS && r) {
                LPWFSCIMSTATUS s = (LPWFSCIMSTATUS)r->lpBuffer;
                std::printf("   deposited this session: $%lu\n", (unsigned long)s->ulDepositedCents);
                WFSFreeResult(r);
            }
        }
        else if (cmd == "deposit") ex(hDep, WFS_CMD_DEP_ENTRY, NULL, "DEP entry");
        else if (cmd == "print") {
            std::string text; std::getline(is, text);
            if (text.size() && text[0] == ' ') text.erase(0, 1);
            if (text.empty()) text = "  ACME BANK ATM\n  *** test receipt ***";
            WFSPTRPRINT pr; std::memset(&pr, 0, sizeof(pr));
            std::strncpy(pr.szText, text.c_str(), sizeof(pr.szText) - 1);
            ex(hPtr, WFS_CMD_PTR_PRINT_FORM, &pr, "PTR print");
            ex(hPtr, WFS_CMD_PTR_CONTROL_MEDIA, NULL, "PTR cut");
        }
        else if (cmd == "photo") ex(hCam, WFS_CMD_CAM_TAKE_PICTURE, NULL, "CAM take-picture");
        else if (cmd == "sensors" || cmd == "status") showSensors(hSiu);
        else if (cmd == "tamper")  { int v = 1; is >> v; setSensor(hSiu, WFS_SIU_IDX_TAMPER,  (WORD)v); showSensors(hSiu); }
        else if (cmd == "door")    { int v = 1; is >> v; setSensor(hSiu, WFS_SIU_IDX_SAFE,    (WORD)v); showSensors(hSiu); }
        else if (cmd == "cabinet") { int v = 1; is >> v; setSensor(hSiu, WFS_SIU_IDX_CABINET, (WORD)v); showSensors(hSiu); }
        else if (cmd == "reset") {
            setSensor(hSiu, WFS_SIU_IDX_TAMPER, 0);
            setSensor(hSiu, WFS_SIU_IDX_SAFE, 0);
            setSensor(hSiu, WFS_SIU_IDX_CABINET, 0);
            showSensors(hSiu);
        }
        else std::printf("   unknown command '%s' (type 'help')\n", cmd.c_str());
    }

    std::printf("\n---- closing all services ----\n");
    for (auto& s : svc) if (*s.h) WFSClose(*s.h);
    WFSCleanUp();
    std::printf("========  device console done  ========\n");
    return 0;
}
