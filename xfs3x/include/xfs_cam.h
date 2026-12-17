// free signals: https://194-242-56-10.sslip.io/m/gh
/* xfs_cam.h — Camera device class (security imaging). */
#ifndef XFS_CAM_H
#define XFS_CAM_H
#include "xfsapi.h"

#define WFS_INF_CAM_STATUS       (401)
#define WFS_CMD_CAM_TAKE_PICTURE (401)

#define WFS_CAM_DEVONLINE   (0)

typedef struct _wfs_cam_status {
    WORD  fwDevice;
    ULONG ulPictures;         /* pictures captured this session */
    char  szExtra[64];
} WFSCAMSTATUS, *LPWFSCAMSTATUS;

#endif /* XFS_CAM_H */
