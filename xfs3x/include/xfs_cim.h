// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/* xfs_cim.h — Cash-In Module (deposit / note recycler) device class. */
#ifndef XFS_CIM_H
#define XFS_CIM_H
#include "xfsapi.h"

#define WFS_INF_CIM_STATUS            (401)
#define WFS_CMD_CIM_CASH_IN_START     (401)   /* begin a deposit                 */
#define WFS_CMD_CIM_CASH_IN           (402)   /* insert notes (escrow)           */
#define WFS_CMD_CIM_CASH_IN_END       (403)   /* accept the deposit (commit)     */
#define WFS_CMD_CIM_CASH_IN_ROLLBACK  (404)   /* return the notes (cancel)       */

#define WFS_CIM_DEVONLINE   (0)

typedef struct _wfs_cim_status {
    WORD  fwDevice;
    ULONG ulEscrowCents;      /* amount currently in escrow (not yet accepted) */
    ULONG ulDepositedCents;   /* total accepted this session                   */
    char  szExtra[64];
} WFSCIMSTATUS, *LPWFSCIMSTATUS;

typedef struct _wfs_cim_cashin {
    char  cCurrencyID[4];
    ULONG ulAmount;           /* value of notes inserted this call */
} WFSCIMCASHIN, *LPWFSCIMCASHIN;

#endif /* XFS_CIM_H */
