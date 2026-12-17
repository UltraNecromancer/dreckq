/*
 * xfs_idc.h — Identification Card (card reader) device class (teaching subset)
 * ---------------------------------------------------------------------------
 * Models the XFS IDC interface for reading a card. The "card data" returned by
 * the simulated reader is an obviously fake TEST track (no real PAN), because
 * this lab teaches the message flow, not card data handling.
 */
#ifndef XFS_IDC_H
#define XFS_IDC_H
#include "xfsapi.h"

/* ---- WFSGetInfo categories --------------------------------------------- */
#define WFS_INF_IDC_STATUS          (301)
#define WFS_INF_IDC_CAPABILITIES    (302)

/* ---- WFSExecute commands ----------------------------------------------- */
#define WFS_CMD_IDC_READ_RAW_DATA   (301)   /* read magnetic/chip tracks       */
#define WFS_CMD_IDC_EJECT_CARD      (302)
#define WFS_CMD_IDC_RETAIN_CARD     (303)
#define WFS_CMD_IDC_READ_CONTACTLESS (304)  /* NFC / contactless tap read      */

/* IDC-specific error */
#define WFS_ERR_IDC_MEDIAJAM        (-402)  /* card jammed in the transport    */

/* which tracks to read (bitmask) */
#define WFS_IDC_TRACK1              (0x0001)
#define WFS_IDC_TRACK2              (0x0002)
#define WFS_IDC_TRACK3              (0x0004)

/* device status */
#define WFS_IDC_DEVONLINE           (0)
#define WFS_IDC_MEDIAPRESENT        (1)
#define WFS_IDC_MEDIANOTPRESENT     (0)

typedef struct _wfs_idc_status {
    WORD fwDevice;         /* WFS_IDC_DEVONLINE / ...      */
    WORD fwMedia;          /* card present?               */
    char szExtra[64];
} WFSIDCSTATUS, *LPWFSIDCSTATUS;

/* One track's data as returned by READ_RAW_DATA. */
typedef struct _wfs_idc_carddata {
    WORD  wDataSource;     /* WFS_IDC_TRACK2 / ...        */
    WORD  wStatus;         /* read ok?                    */
    ULONG ulDataLength;
    char  lpData[80];      /* SIMPLIFIED inline buffer    */
} WFSIDCCARDDATA, *LPWFSIDCCARDDATA;

#endif /* XFS_IDC_H */
