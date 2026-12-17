// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * xfs_cdm.h — Cash Dispenser Module device class (teaching subset)
 * ---------------------------------------------------------------------------
 * Models the CEN/XFS CDM interface: the info categories and execute commands an
 * ATM application uses to query and drive a cash dispenser. Command/category
 * numbers and struct shapes mirror the public spec; payloads are trimmed to the
 * fields that matter for learning the flow.  // SIMPLIFIED where noted.
 */
#ifndef XFS_CDM_H
#define XFS_CDM_H
#include "xfsapi.h"

/* ---- WFSGetInfo categories (WFS_INF_CDM_*) ------------------------------ */
#define WFS_INF_CDM_STATUS          (301)
#define WFS_INF_CDM_CAPABILITIES    (302)
#define WFS_INF_CDM_CASH_UNIT_INFO  (303)

/* ---- WFSExecute commands (WFS_CMD_CDM_*) -------------------------------- */
#define WFS_CMD_CDM_DENOMINATE      (301)   /* plan a note mix, don't move cash */
#define WFS_CMD_CDM_DISPENSE        (302)   /* move notes to the stacker        */
#define WFS_CMD_CDM_PRESENT         (303)   /* open shutter, present to customer */
#define WFS_CMD_CDM_REJECT          (304)
#define WFS_CMD_CDM_RETRACT         (305)
#define WFS_CMD_CDM_SET_FAULT       (306)   /* (lab) inject/clear a device fault */
#define WFS_CMD_CDM_SELFTEST        (307)   /* run the firmware self-test        */
#define WFS_CMD_CDM_REFILL          (308)   /* operator: refill cassettes        */

/* CDM-specific error codes (returned by DISPENSE/PRESENT on a fault) */
#define WFS_ERR_CDM_CASHUNITERROR   (-302)  /* note jam / cassette error         */
#define WFS_ERR_CDM_SAFEDOOROPEN    (-303)  /* refused: safe door open           */
#define WFS_ERR_CDM_TAMPER          (-304)  /* refused: tamper / not secure      */
#define WFS_ERR_CDM_DEVNOTONLINE    (-305)  /* dispenser offline                 */
#define WFS_ERR_CDM_SHUTTERFAIL     (-306)  /* shutter did not open on present   */

/* WFS_CMD_CDM_SET_FAULT payload: a labstate FAULT_* code (0 clears) */
typedef struct _wfs_cdm_setfault { WORD fault; } WFSCDMSETFAULT, *LPWFSCDMSETFAULT;

/* ---- event IDs (WFSRESULT.u.dwEventID) ---------------------------------- */
#define WFS_SRVE_CDM_ITEMSTAKEN       (301)   /* SERVICE: customer took the cash   */
#define WFS_USRE_CDM_CASHUNITTHRESHOLD (302)  /* USER:    a cassette went low/empty */
#define WFS_EXEE_CDM_DELAYEDDISPENSE  (303)   /* EXECUTE: dispense is taking a while */

/* ---- device status enums ------------------------------------------------ */
#define WFS_CDM_DEVONLINE           (0)
#define WFS_CDM_DEVOFFLINE          (1)
#define WFS_CDM_DEVHWERROR          (2)

#define WFS_CDM_DISPOK              (0)
#define WFS_CDM_DISPCUSTATE         (1)     /* a cash unit needs attention      */
#define WFS_CDM_DISPUNKNOWN         (2)

/* cash unit status */
#define WFS_CDM_STATCUOK            (0)
#define WFS_CDM_STATCULOW           (1)
#define WFS_CDM_STATCUEMPTY         (2)

/* ---- WFS_INF_CDM_STATUS payload ---------------------------------------- */
typedef struct _wfs_cdm_status {
    WORD  fwDevice;        /* WFS_CDM_DEVONLINE / ...      */
    WORD  fwDispenser;     /* WFS_CDM_DISPOK / ...         */
    WORD  fwShutter;       /* open/closed (SIMPLIFIED)     */
    WORD  fwSafeDoor;      /* open/closed (SIMPLIFIED)     */
    char  szExtra[128];
} WFSCDMSTATUS, *LPWFSCDMSTATUS;

/* ---- WFS_INF_CDM_CAPABILITIES payload (SIMPLIFIED) --------------------- */
typedef struct _wfs_cdm_caps {
    WORD  wClass;          /* device class id             */
    WORD  fwType;          /* dispenser type              */
    WORD  usMaxDispenseItems;
    BOOL  bShutter;
    BOOL  bSafeDoor;
    char  cCurrency[4];    /* primary currency, e.g. "USD" */
} WFSCDMCAPS, *LPWFSCDMCAPS;

/* ---- one physical cash unit (cassette) --------------------------------- */
typedef struct _wfs_cdm_cashunit {
    USHORT usNumber;       /* cassette number             */
    char   cCurrencyID[4]; /* "USD"                       */
    ULONG  ulValue;        /* denomination, e.g. 20       */
    ULONG  ulCount;        /* notes remaining             */
    USHORT usStatus;       /* WFS_CDM_STATCU*             */
} WFSCDMCASHUNIT, *LPWFSCDMCASHUNIT;

/* ---- WFS_INF_CDM_CASH_UNIT_INFO payload -------------------------------- */
typedef struct _wfs_cdm_cu_info {
    USHORT            usCount;   /* number of cash units    */
    LPWFSCDMCASHUNIT  lpList;    /* array[usCount]          */
} WFSCDMCUINFO, *LPWFSCDMCUINFO;

/* ---- WFS_CMD_CDM_DISPENSE input (SIMPLIFIED) --------------------------- *
 * Real DISPENSE takes a full WFSCDMDENOMINATION with per-cassette counts, mix
 * number, teller id, etc. We keep "give me this amount in this currency" so the
 * teaching focus stays on the request/denominate/dispense/present sequence.    */
typedef struct _wfs_cdm_dispense {
    char  cCurrencyID[4];  /* "USD"                       */
    ULONG ulAmount;        /* total amount requested      */
    BOOL  bPresent;        /* present immediately after?  */
} WFSCDMDISPENSE, *LPWFSCDMDISPENSE;

/* ---- DISPENSE / DENOMINATE output: what mix was chosen ----------------- */
typedef struct _wfs_cdm_denom_item {
    ULONG ulValue;         /* denomination                */
    ULONG ulCount;         /* how many notes of it        */
} WFSCDMDENOMITEM;

typedef struct _wfs_cdm_denomination {
    char            cCurrencyID[4];
    ULONG           ulAmount;    /* total dispensed          */
    USHORT          usCount;     /* number of denom items    */
    WFSCDMDENOMITEM lpItems[8];  /* the chosen mix (SIMPLIFIED fixed cap) */
} WFSCDMDENOMINATION, *LPWFSCDMDENOMINATION;

#endif /* XFS_CDM_H */
