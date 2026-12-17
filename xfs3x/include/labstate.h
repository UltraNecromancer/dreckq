/*
 * labstate.h — shared physical/fault state across Service Providers
 * ---------------------------------------------------------------------------
 * Real ATM peripherals aren't independent: the dispenser will NOT pay out if the
 * safe door is open or a tamper is active, and any device can be jammed/offline.
 * The SPs live in one process, so this small thread-safe module is the "bus"
 * that lets the SIU (sensors) gate the CDM (dispenser) and lets faults be
 * injected into any device. This is what makes tripping a sensor actually *do*
 * something, and what turns a fault into a real WFS_ERR the application handles.
 */
#ifndef LABSTATE_H
#define LABSTATE_H
#include <string>

namespace labstate {

/* generic fault codes (shared across device classes) */
enum {
    FAULT_NONE = 0,
    FAULT_JAM,        /* mechanical jam (CDM notes / IDC card)   */
    FAULT_EMPTY,      /* out of media (CDM cassettes)            */
    FAULT_OFFLINE,    /* device hardware offline                 */
    FAULT_SHUTTER,    /* CDM shutter fault                       */
    FAULT_PAPER_OUT   /* PTR out of paper                        */
};

/* physical-security sensors (set by the SIU SP) */
void setCabinet(bool open);
void setSafe(bool open);
void setTamper(bool on);
bool secure();                     /* true iff cabinet closed, safe closed, no tamper */
std::string insecureReason();      /* "" when secure, else why not                    */

/* per-device fault injection ("CDM" / "IDC" / "PTR" / ...) */
void setFault(const std::string& dev, int fault);
int  fault(const std::string& dev);
std::string faultName(int f);
int  parseFault(const std::string& name);   /* "jam"/"empty"/"offline"/... -> code */
void clearFaults();

}  /* namespace labstate */

#endif /* LABSTATE_H */
