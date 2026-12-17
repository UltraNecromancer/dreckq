// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * atm_demo.cpp — an ATM application written against the XFS 3.x API
 * ---------------------------------------------------------------------------
 * This is the payoff: client code that reads almost exactly like a real XFS
 * terminal app. It runs a withdrawal by opening three logical services and
 * driving them with WFSGetInfo / WFSExecute — the same calls you'd write against
 * a real vendor stack, here hitting the simulated Manager + SPs.
 *
 * Flow:  read card (IDC) -> collect PIN (PIN) -> [host auth] -> query cash units
 *        (CDM) -> dispense (CDM) -> present (CDM) -> eject card (IDC).
 *
 * Build:  see Makefile.   Run:  ./atm_demo [amount]   (default 80)
 */
#include "xfsapi.h"
#include "xfs_cdm.h"
#include "xfs_idc.h"
#include "xfs_pin.h"
#include "xfs_siu.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>

/* Tiny helper: run WFSExecute, print the completion code, free nothing yet. */
static const char* codeName(HRESULT hr) {
    switch (hr) {
    case WFS_SUCCESS:            return "WFS_SUCCESS";
    case WFS_ERR_INVALID_DATA:   return "WFS_ERR_INVALID_DATA";
    case WFS_ERR_SERVICE_NOT_FOUND: return "WFS_ERR_SERVICE_NOT_FOUND";
    case WFS_ERR_UNSUPP_COMMAND: return "WFS_ERR_UNSUPP_COMMAND";
    default:                     return "WFS_ERR_*";
    }
}

int main(int argc, char** argv) {
    ULONG amount = (argc > 1) ? (ULONG)std::strtoul(argv[1], NULL, 10) : 80;

    printf("==================  XFS 3.x ATM demo  ==================\n");

    /* ---- 1. Start the XFS subsystem ---- */
    WFSVERSION ver; std::memset(&ver, 0, sizeof(ver));
    if (WFSStartUp(0x00030303, &ver) != WFS_SUCCESS) { printf("startup failed\n"); return 1; }

    HSERVICE hCard = 0, hPin = 0, hCash = 0, hSiu = 0;
    LPWFSRESULT r = NULL;

    /* ---- 2. Open the logical services (registry lookup happens here) ---- */
    if (WFSOpen("CardReader1", 0, "atm_demo", 0, 0, 0x00030303, NULL, NULL, &hCard) != WFS_SUCCESS ||
        WFSOpen("PinPad1",     0, "atm_demo", 0, 0, 0x00030303, NULL, NULL, &hPin)  != WFS_SUCCESS ||
        WFSOpen("CurrencyDispenser1", 0, "atm_demo", 0, 0, 0x00030303, NULL, NULL, &hCash) != WFS_SUCCESS ||
        WFSOpen("SensorsIndicators1", 0, "atm_demo", 0, 0, 0x00030303, NULL, NULL, &hSiu) != WFS_SUCCESS) {
        printf("WFSOpen failed\n"); WFSCleanUp(); return 1;
    }

    /* ---- physical security check (SIU) before we transact ---- */
    printf("\n---- physical security check (SIU) ----\n");
    if (WFSGetInfo(hSiu, WFS_INF_SIU_STATUS, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSSIUSTATUS s = (LPWFSSIUSTATUS)r->lpBuffer;
        printf("[APP] cabinet=%s safe=%s tamper=%s -> %s\n",
               s->fwCabinetDoor ? "OPEN" : "closed",
               s->fwSafeDoor ? "OPEN" : "closed",
               s->fwTamper ? "TAMPERED" : "ok", s->szExtra);
        WFSFreeResult(r); r = NULL;
    }

    printf("\n---- read card ----\n");
    if (WFSExecute(hCard, WFS_CMD_IDC_READ_RAW_DATA, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSIDCCARDDATA cd = (LPWFSIDCCARDDATA)r->lpBuffer;
        printf("[APP] track2 = %s\n", cd->lpData);
        WFSFreeResult(r); r = NULL;
    }

    printf("\n---- collect PIN ----\n");
    WFSPINGETPIN gp; std::memset(&gp, 0, sizeof(gp)); gp.usMinLen = 4; gp.usMaxLen = 4;
    if (WFSExecute(hPin, WFS_CMD_PIN_GET_PIN, &gp, 0, &r) == WFS_SUCCESS) {
        LPWFSPINENTRY pe = (LPWFSPINENTRY)r->lpBuffer;
        printf("[APP] customer entered %u digits (PIN stays in the secure module)\n", pe->usDigits);
        WFSFreeResult(r); r = NULL;
    }
    /* form the encrypted PIN block that would go to the host */
    if (WFSExecute(hPin, WFS_CMD_PIN_GET_PINBLOCK, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSPINBLOCK pb = (LPWFSPINBLOCK)r->lpBuffer;
        printf("[APP] PIN block: %lu bytes, format %s (opaque)\n",
               (unsigned long)pb->ulPinBlockLen, pb->szFormat);
        WFSFreeResult(r); r = NULL;
    }

    printf("\n---- [host authorization] ----\n");
    printf("[APP] (simulated) sent PIN block + track2 to host; host approved $%lu\n",
           (unsigned long)amount);

    printf("\n---- query cash units ----\n");
    if (WFSGetInfo(hCash, WFS_INF_CDM_CASH_UNIT_INFO, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSCDMCUINFO info = (LPWFSCDMCUINFO)r->lpBuffer;
        for (USHORT i = 0; i < info->usCount; ++i) {
            LPWFSCDMCASHUNIT u = &info->lpList[i];
            printf("[APP]   cassette %u: %s%lu  x %lu notes\n",
                   (unsigned)u->usNumber, u->cCurrencyID,
                   (unsigned long)u->ulValue, (unsigned long)u->ulCount);
        }
        WFSFreeResult(r); r = NULL;
    }

    printf("\n---- dispense $%lu ----\n", (unsigned long)amount);
    WFSCDMDISPENSE req; std::memset(&req, 0, sizeof(req));
    std::strcpy(req.cCurrencyID, "USD"); req.ulAmount = amount; req.bPresent = FALSE;
    HRESULT hr = WFSExecute(hCash, WFS_CMD_CDM_DISPENSE, &req, 0, &r);
    printf("[APP] DISPENSE -> %s\n", codeName(hr));
    if (hr == WFS_SUCCESS) {
        LPWFSCDMDENOMINATION d = (LPWFSCDMDENOMINATION)r->lpBuffer;
        printf("[APP] mix chosen for $%lu:\n", (unsigned long)d->ulAmount);
        for (USHORT i = 0; i < d->usCount; ++i)
            printf("[APP]   %lu x %s%lu\n", (unsigned long)d->lpItems[i].ulCount,
                   d->cCurrencyID, (unsigned long)d->lpItems[i].ulValue);
        WFSFreeResult(r); r = NULL;

        printf("\n---- present ----\n");
        if (WFSExecute(hCash, WFS_CMD_CDM_PRESENT, NULL, 0, &r) == WFS_SUCCESS) {
            printf("[APP] cash presented to customer\n");
            WFSFreeResult(r); r = NULL;
        }
    } else if (r) { WFSFreeResult(r); r = NULL; }

    printf("\n---- eject card ----\n");
    if (WFSExecute(hCard, WFS_CMD_IDC_EJECT_CARD, NULL, 0, &r) == WFS_SUCCESS) {
        printf("[APP] card returned\n"); WFSFreeResult(r); r = NULL;
    }

    /* ---- close everything ---- */
    printf("\n---- shutdown ----\n");
    WFSClose(hCard); WFSClose(hPin); WFSClose(hCash); WFSClose(hSiu);
    WFSCleanUp();
    printf("\n==================  transaction complete  ==================\n");
    return 0;
}
