/*
 * async_demo.cpp — the XFS 3.x asynchronous + event model in action
 * ---------------------------------------------------------------------------
 * Shows the real XFS programming style: register for events, fire commands
 * asynchronously, and drive a message loop that receives completions and
 * unsolicited events — instead of blocking on synchronous calls.
 *
 * Demonstrates:
 *   - WFSRegister for SERVICE / USER / EXECUTE event classes
 *   - WFSAsyncExecute (dispense) -> WFS_EXECUTE_COMPLETE, with in-flight
 *     WFS_EXECUTE_EVENT (delayed dispense) and WFS_USER_EVENT (cash-unit low)
 *   - WFS_SERVICE_EVENT (items taken) after present
 *   - WFSLock / WFSUnlock exclusive-access arbitration (contention)
 *   - WFSCancelAsyncRequest (a canceled command completes WFS_ERR_CANCELED)
 *
 * Build:  make async_demo    Run: ./async_demo
 */
#include "xfsapi.h"
#include "xfs_cdm.h"

#include <cstdio>
#include <cstring>

static const char* msgName(DWORD m) {
    switch (m) {
    case WFS_EXECUTE_COMPLETE: return "EXECUTE_COMPLETE";
    case WFS_SERVICE_EVENT:    return "SERVICE_EVENT";
    case WFS_USER_EVENT:       return "USER_EVENT";
    case WFS_EXECUTE_EVENT:    return "EXECUTE_EVENT";
    case WFS_SYSTEM_EVENT:     return "SYSTEM_EVENT";
    default:                   return "?";
    }
}
static const char* eventName(DWORD id) {
    switch (id) {
    case WFS_SRVE_CDM_ITEMSTAKEN:        return "CDM_ITEMSTAKEN";
    case WFS_USRE_CDM_CASHUNITTHRESHOLD: return "CDM_CASHUNITTHRESHOLD";
    case WFS_EXEE_CDM_DELAYEDDISPENSE:   return "CDM_DELAYEDDISPENSE";
    default:                             return "?";
    }
}

/* Drain the message queue until we see the EXECUTE_COMPLETE for `reqId`. */
static void pumpUntilComplete(WFSHWND win, REQUESTID reqId) {
    WFSMSG msg;
    while (WfsGetMessage(win, &msg, 3000)) {
        if (msg.message == WFS_EXECUTE_COMPLETE) {
            printf("  [MSG] EXECUTE_COMPLETE req=%lu hResult=%ld\n",
                   (unsigned long)msg.RequestID, msg.lpResult ? (long)msg.lpResult->hResult : 0);
            if (msg.lpResult) WFSFreeResult(msg.lpResult);
            if (msg.RequestID == reqId) return;
        } else {
            DWORD id = msg.lpResult ? msg.lpResult->u.dwEventID : 0;
            printf("  [MSG] %-16s event=%s", msgName(msg.message), eventName(id));
            if (id == WFS_USRE_CDM_CASHUNITTHRESHOLD && msg.lpResult && msg.lpResult->lpBuffer) {
                LPWFSCDMCASHUNIT cu = (LPWFSCDMCASHUNIT)msg.lpResult->lpBuffer;
                printf("  (cassette %u %s%lu now %lu notes -> %s)", cu->usNumber, cu->cCurrencyID,
                       (unsigned long)cu->ulValue, (unsigned long)cu->ulCount,
                       cu->usStatus == WFS_CDM_STATCUEMPTY ? "EMPTY" : "LOW");
            }
            printf("\n");
            if (msg.lpResult) WFSFreeResult(msg.lpResult);
        }
    }
}

int main(void) {
    printf("==============  XFS 3.x async + event demo  ==============\n");
    WFSVERSION ver; std::memset(&ver, 0, sizeof(ver));
    WFSStartUp(0x00030303, &ver);

    HSERVICE hCash = 0;
    if (WFSOpen("CurrencyDispenser1", 0, "async_demo", 0, 0, 0x00030303, NULL, NULL, &hCash) != WFS_SUCCESS) {
        printf("open failed\n"); WFSCleanUp(); return 1;
    }

    WFSHWND win = WfsCreateWindow();
    /* subscribe to all three interesting event classes in one call */
    WFSRegister(hCash, WFS_SERVICE_EVENTS | WFS_USER_EVENTS | WFS_EXECUTE_EVENTS, win);

    /* ---- locking: show exclusive-access arbitration ---- */
    printf("\n---- WFSLock arbitration ----\n");
    LPWFSRESULT lk = NULL;
    printf("[APP] WFSLock #1 -> %s\n", WFSLock(hCash, 0, &lk) == WFS_SUCCESS ? "acquired" : "failed");
    if (lk) WFSFreeResult(lk);
    printf("[APP] WFSLock #2 (contention) -> %s\n",
           WFSLock(hCash, 0, &lk) == WFS_ERR_LOCKED ? "WFS_ERR_LOCKED (as expected)" : "unexpected");
    WFSUnlock(hCash);
    printf("[APP] WFSUnlock -> released\n");

    /* ---- async dispense $120 (touches the $100 cassette -> threshold event) ---- */
    printf("\n---- WFSAsyncExecute DISPENSE $120 ----\n");
    WFSCDMDISPENSE req; std::memset(&req, 0, sizeof(req));
    std::strcpy(req.cCurrencyID, "USD"); req.ulAmount = 120;
    REQUESTID rid = 0;
    HRESULT hr = WFSAsyncExecute(hCash, WFS_CMD_CDM_DISPENSE, &req, win, 0, &rid);
    printf("[APP] async accepted, RequestID=%lu (returns immediately) hr=%ld\n", (unsigned long)rid, (long)hr);
    printf("[APP] ...now pumping the message loop for events + completion...\n");
    pumpUntilComplete(win, rid);   /* req must stay in scope until here */

    /* ---- async present -> SERVICE ITEMSTAKEN event ---- */
    printf("\n---- WFSAsyncExecute PRESENT ----\n");
    REQUESTID rid2 = 0;
    WFSAsyncExecute(hCash, WFS_CMD_CDM_PRESENT, NULL, win, 0, &rid2);
    pumpUntilComplete(win, rid2);

    /* ---- cancel: fire then immediately cancel; completion is WFS_ERR_CANCELED ---- */
    printf("\n---- WFSCancelAsyncRequest ----\n");
    WFSCDMDISPENSE req2; std::memset(&req2, 0, sizeof(req2));
    std::strcpy(req2.cCurrencyID, "USD"); req2.ulAmount = 60;
    REQUESTID rid3 = 0;
    WFSAsyncExecute(hCash, WFS_CMD_CDM_DISPENSE, &req2, win, 0, &rid3);
    WFSCancelAsyncRequest(hCash, rid3);
    printf("[APP] canceled RequestID=%lu before it ran\n", (unsigned long)rid3);
    pumpUntilComplete(win, rid3);

    WFSDeregister(hCash, WFS_SERVICE_EVENTS | WFS_USER_EVENTS | WFS_EXECUTE_EVENTS, win);
    WFSClose(hCash);
    WFSCleanUp();              /* joins all async workers */
    WfsDestroyWindow(win);     /* safe now: no worker can still post to it */
    printf("\n==============  done  ==============\n");
    return 0;
}
