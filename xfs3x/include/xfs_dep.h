// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/* xfs_dep.h — Depository (envelope / cheque deposit) device class. */
#ifndef XFS_DEP_H
#define XFS_DEP_H
#include "xfsapi.h"

#define WFS_INF_DEP_STATUS      (401)
#define WFS_CMD_DEP_ENTRY       (401)   /* take an envelope/cheque into the safe */
#define WFS_CMD_DEP_DISPENSE    (402)   /* dispense a blank envelope             */
#define WFS_CMD_DEP_RETRACT     (403)

#define WFS_DEP_DEVONLINE   (0)

typedef struct _wfs_dep_status {
    WORD  fwDevice;
    ULONG ulEnvDeposited;     /* envelopes taken into the safe this session */
    char  szExtra[64];
} WFSDEPSTATUS, *LPWFSDEPSTATUS;

#endif /* XFS_DEP_H */
