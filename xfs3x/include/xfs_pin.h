/*
 * xfs_pin.h — PIN keypad / encryptor device class (teaching subset)
 * ---------------------------------------------------------------------------
 * Models the XFS PIN interface for collecting a PIN. The most important lesson
 * lives here: WFS_CMD_PIN_GET_PIN returns the *number of digits entered*, NOT
 * the PIN. On a real EPP the clear PIN never leaves the secure module — it is
 * captured and encrypted inside the hardware. Our simulator honors that: the
 * "PIN block" it returns is opaque and there is no clear-PIN field at all.
 */
#ifndef XFS_PIN_H
#define XFS_PIN_H
#include "xfsapi.h"

/* ---- WFSGetInfo categories --------------------------------------------- */
#define WFS_INF_PIN_STATUS          (301)
#define WFS_INF_PIN_CAPABILITIES    (302)

/* ---- WFSExecute commands ----------------------------------------------- */
#define WFS_CMD_PIN_GET_PIN         (301)   /* collect PIN digits (secure)     */
#define WFS_CMD_PIN_GET_PINBLOCK    (302)   /* form an encrypted PIN block     */

typedef struct _wfs_pin_status {
    WORD fwDevice;
    WORD fwEncStat;        /* encryptor/key state         */
    char szExtra[64];
} WFSPINSTATUS, *LPWFSPINSTATUS;

/* Input for GET_PIN: how many digits to accept. */
typedef struct _wfs_pin_getpin {
    USHORT usMinLen;
    USHORT usMaxLen;
    BOOL   bAutoEnd;
} WFSPINGETPIN, *LPWFSPINGETPIN;

/* Output of GET_PIN: only the count of digits — never the digits themselves. */
typedef struct _wfs_pin_entry {
    USHORT usDigits;       /* how many keys were pressed  */
    WORD   wCompletion;    /* how entry ended (enter/cancel) */
} WFSPINENTRY, *LPWFSPINENTRY;

/* Output of GET_PINBLOCK: an opaque encrypted block (no clear PIN, ever). */
typedef struct _wfs_pin_block {
    ULONG ulPinBlockLen;
    BYTE  lpbPinBlock[16]; /* opaque ciphertext (simulated) */
    char  szFormat[16];    /* e.g. "ISO-0" (format only)   */
} WFSPINBLOCK, *LPWFSPINBLOCK;

#endif /* XFS_PIN_H */
