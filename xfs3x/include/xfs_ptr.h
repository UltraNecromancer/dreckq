/* xfs_ptr.h — Receipt Printer device class. */
#ifndef XFS_PTR_H
#define XFS_PTR_H
#include "xfsapi.h"

#define WFS_INF_PTR_STATUS         (401)
#define WFS_CMD_PTR_PRINT_FORM     (401)   /* print text onto the receipt   */
#define WFS_CMD_PTR_CONTROL_MEDIA  (402)   /* cut / eject the receipt        */

#define WFS_PTR_DEVONLINE   (0)
#define WFS_PTR_PAPEROK     (0)
#define WFS_PTR_PAPERLOW    (1)
#define WFS_PTR_PAPEROUT    (2)

/* PTR-specific error */
#define WFS_ERR_PTR_NOPAPER (-401)  /* out of paper */

typedef struct _wfs_ptr_status {
    WORD fwDevice;
    WORD fwPaper;             /* WFS_PTR_PAPEROK / LOW / OUT */
    char szExtra[64];
} WFSPTRSTATUS, *LPWFSPTRSTATUS;

typedef struct _wfs_ptr_print {
    char szText[256];         /* the receipt text to print */
} WFSPTRPRINT, *LPWFSPTRPRINT;

#endif /* XFS_PTR_H */
