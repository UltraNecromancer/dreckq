/*
 * sp_siu.cpp — simulated Sensors & Indicators Unit Service Provider
 * ---------------------------------------------------------------------------
 * Reports the ATM's physical-security sensors. Initial states come from
 * xfs_devices.conf [SIU]. This is the device class defenders care about most:
 * a cabinet/safe door opening or a tamper trip is the signal of a physical
 * (black-box / cash-out) attack in progress.
 */
#include "spi.h"
#include "xfs_siu.h"
#include "labconf.h"
#include "labstate.h"
#include <cstdio>
#include <cstring>

namespace {

class SiuSP : public ServiceProvider {
public:
    const char* deviceClass() const { return "SIU"; }

    HRESULT open() {
        labconf::load();
        cabinet_ = (WORD)atoiConf("cabinet_door", 0);
        safe_    = (WORD)atoiConf("safe_door", 0);
        tamper_  = (WORD)atoiConf("tamper", 0);
        vandal_  = (WORD)atoiConf("vandal_shield", 0);
        opsw_    = (WORD)atoiConf("operator_switch", 1);
        ups_     = (WORD)atoiConf("ups", 0);
        /* publish the initial physical state so the dispenser can gate on it */
        labstate::setCabinet(cabinet_ != 0);
        labstate::setSafe(safe_ != 0);
        labstate::setTamper(tamper_ != 0);
        std::printf("  [SIU-SP] opened (physical sensors monitored)\n");
        return WFS_SUCCESS;
    }
    HRESULT close() { std::printf("  [SIU-SP] closed\n"); return WFS_SUCCESS; }

    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_SIU_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        LPWFSRESULT res;
        LPWFSSIUSTATUS s = (LPWFSSIUSTATUS)NewResult(&res, h, WFS_SUCCESS,
                                WFS_INF_SIU_STATUS, sizeof(WFSSIUSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        s->fwCabinetDoor = cabinet_; s->fwSafeDoor = safe_;
        s->fwTamper = tamper_; s->fwVandalShield = vandal_;
        s->fwOperatorSwitch = opsw_; s->fwUps = ups_;
        bool secure = (cabinet_ == WFS_SIU_CLOSED && safe_ == WFS_SIU_CLOSED &&
                       tamper_ == WFS_SIU_NOT_TAMPERED);
        std::strncpy(s->szExtra, secure ? "all physical sensors secure"
                                        : "ATTENTION: a physical sensor is not secure",
                     sizeof(s->szExtra) - 1);
        *out = res;
        return WFS_SUCCESS;
    }

    HRESULT execute(HSERVICE h, DWORD cmd, void* data, LPWFSRESULT* out) {
        if (cmd == WFS_CMD_SIU_ENABLE_EVENTS) {
            XfsLog("  [SIU-SP] sensor events enabled\n");
            *out = 0; NewResult(out, h, WFS_SUCCESS, cmd, 0);
            return WFS_SUCCESS;
        }
        if (cmd == WFS_CMD_SIU_SET_SENSOR) {
            LPWFSSIUSETSENSOR s = (LPWFSSIUSETSENSOR)data;
            if (!s) return WFS_ERR_INVALID_DATA;
            const char* name = "sensor";
            switch (s->sensor) {
                case WFS_SIU_IDX_CABINET:  cabinet_ = s->state; labstate::setCabinet(s->state != 0); name = "cabinet door"; break;
                case WFS_SIU_IDX_SAFE:     safe_    = s->state; labstate::setSafe(s->state != 0);    name = "safe door";     break;
                case WFS_SIU_IDX_TAMPER:   tamper_  = s->state; labstate::setTamper(s->state != 0);  name = "tamper";        break;
                case WFS_SIU_IDX_VANDAL:   vandal_  = s->state; name = "vandal shield"; break;
                case WFS_SIU_IDX_OPERATOR: opsw_    = s->state; name = "operator switch"; break;
                case WFS_SIU_IDX_UPS:      ups_     = s->state; name = "UPS";           break;
                default: return WFS_ERR_INVALID_DATA;
            }
            XfsLog("  [SIU-SP] *** %s -> %s ***\n", name,
                   s->state ? "OPEN/ALARM" : "secure/closed");
            /* raise a SERVICE event so a registered app is notified of the change */
            WFSSIUSTATUS ev; std::memset(&ev, 0, sizeof(ev));
            ev.fwCabinetDoor = cabinet_; ev.fwSafeDoor = safe_; ev.fwTamper = tamper_;
            ev.fwVandalShield = vandal_; ev.fwOperatorSwitch = opsw_; ev.fwUps = ups_;
            ManagerPostEvent(h, WFS_SERVICE_EVENTS, WFS_SRVE_SIU_PORT_STATUS, &ev, sizeof(ev));
            *out = 0; NewResult(out, h, WFS_SUCCESS, cmd, 0);
            return WFS_SUCCESS;
        }
        return WFS_ERR_UNSUPP_COMMAND;
    }

private:
    static int atoiConf(const char* key, int def) {
        std::string v = labconf::get("SIU", key, "");
        return v.empty() ? def : std::atoi(v.c_str());
    }
    WORD cabinet_, safe_, tamper_, vandal_, opsw_, ups_;
};

} /* namespace */

ServiceProvider* CreateSiuSP() { return new SiuSP(); }
