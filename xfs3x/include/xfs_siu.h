/*
 * xfs_siu.h — Sensors & Indicators Unit device class (teaching subset)
 * ---------------------------------------------------------------------------
 * The SIU exposes an ATM's physical-security and environmental sensors: cabinet
 * and safe doors, tamper and vandal detection, the operator (supervisor) switch,
 * UPS state, etc. In real ATM security this is where physical attacks show up —
 * so it's the most defensively-interesting device class to simulate.
 */
#ifndef XFS_SIU_H
#define XFS_SIU_H
#include "xfsapi.h"

/* ---- WFSGetInfo categories --------------------------------------------- */
#define WFS_INF_SIU_STATUS          (301)
#define WFS_INF_SIU_CAPABILITIES    (302)

/* ---- WFSExecute commands ----------------------------------------------- */
#define WFS_CMD_SIU_ENABLE_EVENTS   (301)   /* subscribe to sensor changes    */
#define WFS_CMD_SIU_SET_INDICATOR   (302)   /* drive an indicator lamp/relay   */
#define WFS_CMD_SIU_SET_SENSOR      (303)   /* (lab) force a sensor state       */

/* ---- events ------------------------------------------------------------ */
#define WFS_SRVE_SIU_PORT_STATUS    (301)   /* SERVICE: a sensor changed state  */

/* sensor index for WFS_CMD_SIU_SET_SENSOR */
#define WFS_SIU_IDX_CABINET   (0)
#define WFS_SIU_IDX_SAFE      (1)
#define WFS_SIU_IDX_TAMPER    (2)
#define WFS_SIU_IDX_VANDAL    (3)
#define WFS_SIU_IDX_OPERATOR  (4)
#define WFS_SIU_IDX_UPS       (5)

typedef struct _wfs_siu_setsensor {
    WORD sensor;    /* WFS_SIU_IDX_*   */
    WORD state;     /* 0 = secure/closed, 1 = open/alarm */
} WFSSIUSETSENSOR, *LPWFSSIUSETSENSOR;

/* ---- sensor states ----------------------------------------------------- */
#define WFS_SIU_CLOSED        (0)
#define WFS_SIU_OPEN          (1)
#define WFS_SIU_NOT_TAMPERED  (0)
#define WFS_SIU_TAMPERED      (1)
#define WFS_SIU_RUN           (0)   /* operator switch in RUN (normal)         */
#define WFS_SIU_SUPERVISOR    (1)   /* operator switch in SUPERVISOR mode      */
#define WFS_SIU_OK            (0)
#define WFS_SIU_ALARM         (1)

typedef struct _wfs_siu_status {
    WORD fwCabinetDoor;     /* WFS_SIU_CLOSED / OPEN            */
    WORD fwSafeDoor;        /* WFS_SIU_CLOSED / OPEN            */
    WORD fwTamper;          /* WFS_SIU_NOT_TAMPERED / TAMPERED  */
    WORD fwVandalShield;    /* WFS_SIU_CLOSED / OPEN            */
    WORD fwOperatorSwitch;  /* WFS_SIU_RUN / SUPERVISOR         */
    WORD fwUps;             /* WFS_SIU_OK / ALARM (on battery)  */
    char szExtra[64];
} WFSSIUSTATUS, *LPWFSSIUSTATUS;

#endif /* XFS_SIU_H */
