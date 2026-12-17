// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * devices_demo.cpp — exercise the extra XFS device classes (CIM/PTR/DEP/CAM)
 * the same way an ATM app would: open by logical name, GetInfo status, Execute.
 * Build: make devices_demo   Run: ./devices_demo
 */
#include "xfsapi.h"
#include "xfs_cim.h"
#include "xfs_ptr.h"
#include "xfs_dep.h"
#include "xfs_cam.h"
#include <cstdio>
#include <cstring>

static HSERVICE openSvc(const char* name) {
    HSERVICE h = 0;
    if (WFSOpen(name, 0, "devices_demo", 0, 0, 0x00030303, NULL, NULL, &h) != WFS_SUCCESS)
        std::printf("[APP] open %s FAILED\n", name);
    return h;
}

int main(void) {
    std::printf("==========  extra device classes demo  ==========\n");
    WFSVERSION ver; std::memset(&ver, 0, sizeof(ver));
    WFSStartUp(0x00030303, &ver);
    LPWFSRESULT r = NULL;

    HSERVICE hCim = openSvc("CashAcceptor1"), hPtr = openSvc("ReceiptPrinter1"),
             hDep = openSvc("Depository1"),  hCam = openSvc("Camera1");

    /* CIM: a $60 deposit (two notes), then accept */
    std::printf("\n-- CIM (cash-in / recycler): deposit --\n");
    WFSExecute(hCim, WFS_CMD_CIM_CASH_IN_START, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    WFSCIMCASHIN in; std::memset(&in, 0, sizeof(in)); std::strcpy(in.cCurrencyID, "USD");
    in.ulAmount = 20; WFSExecute(hCim, WFS_CMD_CIM_CASH_IN, &in, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    in.ulAmount = 40; WFSExecute(hCim, WFS_CMD_CIM_CASH_IN, &in, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    WFSExecute(hCim, WFS_CMD_CIM_CASH_IN_END, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    if (WFSGetInfo(hCim, WFS_INF_CIM_STATUS, NULL, 0, &r) == WFS_SUCCESS) {
        LPWFSCIMSTATUS s = (LPWFSCIMSTATUS)r->lpBuffer;
        std::printf("[APP] CIM deposited this session: $%lu\n", (unsigned long)s->ulDepositedCents);
        WFSFreeResult(r); r = NULL;
    }

    /* CAM: capture a security image */
    std::printf("\n-- CAM (camera) --\n");
    WFSExecute(hCam, WFS_CMD_CAM_TAKE_PICTURE, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}

    /* DEP: take a cheque envelope, dispense a blank, retract uncollected media */
    std::printf("\n-- DEP (depository) --\n");
    WFSExecute(hDep, WFS_CMD_DEP_ENTRY, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    WFSExecute(hDep, WFS_CMD_DEP_DISPENSE, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    WFSExecute(hDep, WFS_CMD_DEP_RETRACT, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}

    /* PTR: print + cut a receipt */
    std::printf("\n-- PTR (receipt printer) --\n");
    WFSPTRPRINT pr; std::memset(&pr, 0, sizeof(pr));
    std::strncpy(pr.szText, "  ACME BANK ATM\n  Deposit  : $60.00\n  Thank you!", sizeof(pr.szText) - 1);
    WFSExecute(hPtr, WFS_CMD_PTR_PRINT_FORM, &pr, 0, &r); if (r){WFSFreeResult(r);r=NULL;}
    WFSExecute(hPtr, WFS_CMD_PTR_CONTROL_MEDIA, NULL, 0, &r); if (r){WFSFreeResult(r);r=NULL;}

    WFSClose(hCim); WFSClose(hPtr); WFSClose(hDep); WFSClose(hCam);
    WFSCleanUp();
    std::printf("\n==========  done  ==========\n");
    return 0;
}
