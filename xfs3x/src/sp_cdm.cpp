// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * sp_cdm.cpp — Cash Dispenser Service Provider (protocol translator)
 * ---------------------------------------------------------------------------
 * The SP no longer owns the cash. It translates WFS commands into the device
 * command protocol and talks to the dispenser FIRMWARE (cdm_firmware.h) over a
 * framed bus — exactly like a real SP driving hardware over USB/serial. The
 * firmware owns the cassettes, NVRAM, faults and self-test. Every bus frame is
 * logged (xfs.log) so the SP<->firmware conversation is visible.
 */
#include "spi.h"
#include "xfs_cdm.h"
#include "cdm_firmware.h"
#include "devicebus.h"
#include "labstate.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <sstream>
#include <vector>

namespace {

/* value of key= in a space-delimited body */
std::string arg(const std::string& body, const std::string& key) {
    std::istringstream is(body); std::string tok;
    while (is >> tok)
        if (tok.compare(0, key.size() + 1, key + "=") == 0) return tok.substr(key.size() + 1);
    return "";
}
std::string firstTok(const std::string& body) { std::istringstream is(body); std::string t; is >> t; return t; }

class CdmSP : public ServiceProvider {
public:
    const char* deviceClass() const { return "CDM"; }

    HRESULT open() {
        std::string id = bus("IDENT");
        XfsLog("  [CDM-SP] connected to firmware: %s\n", id.c_str());
        return WFS_SUCCESS;
    }
    HRESULT close() { std::printf("  [CDM-SP] closed\n"); return WFS_SUCCESS; }

    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        switch (cat) {
        case WFS_INF_CDM_STATUS:         return infoStatus(h, out);
        case WFS_INF_CDM_CAPABILITIES:   return infoCaps(h, out);
        case WFS_INF_CDM_CASH_UNIT_INFO: return infoCashUnits(h, out);
        default:                         return WFS_ERR_UNSUPP_CATEGORY;
        }
    }

    HRESULT execute(HSERVICE h, DWORD cmd, void* data, LPWFSRESULT* out) {
        switch (cmd) {
        case WFS_CMD_CDM_DISPENSE: return cmdDispense(h, (LPWFSCDMDISPENSE)data, out);
        case WFS_CMD_CDM_PRESENT:  return cmdPresent(h, out);
        case WFS_CMD_CDM_SET_FAULT: {
            LPWFSCDMSETFAULT sf = (LPWFSCDMSETFAULT)data;
            int f = sf ? sf->fault : labstate::FAULT_NONE;
            bus("SETFAULT code=" + std::to_string(f));
            XfsLog("  [CDM-SP] fault %s\n", f ? ("injected: " + labstate::faultName(f)).c_str() : "cleared");
            return ok(h, cmd, out);
        }
        case WFS_CMD_CDM_SELFTEST: {
            std::string r = bus("SELFTEST");
            XfsLog("  [CDM-SP] self-test -> %s\n", r.c_str());
            if (firstTok(r) != "OK") return fail(h, cmd, out, WFS_ERR_CDM_CASHUNITERROR, "self-test failed");
            return ok(h, cmd, out);
        }
        case WFS_CMD_CDM_REFILL: {
            std::string r = bus("REFILL");
            XfsLog("  [CDM-SP] operator REFILL -> %s\n", r.c_str());
            return ok(h, cmd, out);
        }
        default: return WFS_ERR_UNSUPP_COMMAND;
        }
    }

private:
    long seq_ = 0;
    /* the bus to this CDM's firmware: a firmware process if LAB_FIRMWARE is set, else in-process */
    DeviceBus bus_{ "CDM", [](const std::string& f) { return cdmFirmware().transceive(f); } };

    /* one bus transaction: frame it, log it, transceive, log the reply, return the reply body */
    std::string bus(const std::string& body) {
        std::string req = CdmFirmware::buildFrame(++seq_, body);
        XfsLog("  [bus >>] %s\n", req.c_str());
        std::string resp = bus_.transceive(req);
        XfsLog("  [bus <<] %s\n", resp.c_str());
        long s; std::string rbody;
        if (!CdmFirmware::parseFrame(resp, s, rbody)) return "NAK code=99 msg=frame";
        return rbody;
    }

    HRESULT ok(HSERVICE h, DWORD cmd, LPWFSRESULT* out) {
        LPWFSRESULT res; NewResult(&res, h, WFS_SUCCESS, cmd, 0); *out = res; return WFS_SUCCESS;
    }
    HRESULT fail(HSERVICE h, DWORD cmd, LPWFSRESULT* out, HRESULT err, const char* why) {
        XfsLog("  [CDM-SP] command FAILED: %s (hr=%ld)\n", why, (long)err);
        LPWFSRESULT res; NewResult(&res, h, err, cmd, 0); *out = res; return err;
    }
    /* map a firmware ERR body to a WFS_ERR_CDM_* code */
    HRESULT mapErr(const std::string& body) {
        int code = std::atoi(arg(body, "code").c_str());
        std::string msg = arg(body, "msg");
        switch (code) {
        case 1: case 2: return WFS_ERR_CDM_CASHUNITERROR;
        case 3:         return WFS_ERR_CDM_DEVNOTONLINE;
        case 4:         return WFS_ERR_CDM_SHUTTERFAIL;
        case 5:         return msg == "safe_door_open" ? WFS_ERR_CDM_SAFEDOOROPEN : WFS_ERR_CDM_TAMPER;
        case 6:         return WFS_ERR_INVALID_DATA;
        default:        return WFS_ERR_CDM_DEVNOTONLINE;   /* NAK / bus / unknown */
        }
    }

    HRESULT infoStatus(HSERVICE h, LPWFSRESULT* out) {
        std::string r = bus("STATUS");
        LPWFSRESULT res;
        LPWFSCDMSTATUS s = (LPWFSCDMSTATUS)NewResult(&res, h, WFS_SUCCESS, WFS_INF_CDM_STATUS, sizeof(WFSCDMSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        std::string dev = arg(r, "device");
        int fault = std::atoi(arg(r, "fault").c_str());
        bool secure = arg(r, "secure") == "1";
        s->fwDevice = dev == "offline" ? WFS_CDM_DEVOFFLINE : dev == "hwerror" ? WFS_CDM_DEVHWERROR : WFS_CDM_DEVONLINE;
        s->fwDispenser = (fault != 0 || !secure) ? WFS_CDM_DISPCUSTATE : WFS_CDM_DISPOK;
        if (!secure)      std::snprintf(s->szExtra, sizeof(s->szExtra), "NOT SECURE: %s (fw %s)", labstate::insecureReason().c_str(), CdmFirmware::FWVER);
        else if (fault)   std::snprintf(s->szExtra, sizeof(s->szExtra), "FAULT: %s (fw %s)", labstate::faultName(fault).c_str(), CdmFirmware::FWVER);
        else              std::snprintf(s->szExtra, sizeof(s->szExtra), "dispenser online (%s fw %s)", CdmFirmware::MODEL, CdmFirmware::FWVER);
        *out = res; return WFS_SUCCESS;
    }

    HRESULT infoCaps(HSERVICE h, LPWFSRESULT* out) {
        LPWFSRESULT res;
        LPWFSCDMCAPS c = (LPWFSCDMCAPS)NewResult(&res, h, WFS_SUCCESS, WFS_INF_CDM_CAPABILITIES, sizeof(WFSCDMCAPS));
        if (!c) return WFS_ERR_INTERNAL_ERROR;
        c->wClass = 1; c->usMaxDispenseItems = 40; c->bShutter = TRUE; c->bSafeDoor = TRUE;
        std::strcpy(c->cCurrency, "USD");
        *out = res; return WFS_SUCCESS;
    }

    /* CASH_UNIT_INFO: ask the firmware for counts, build the WFS array */
    HRESULT infoCashUnits(HSERVICE h, LPWFSRESULT* out) {
        std::string r = bus("COUNTS");
        std::string units = arg(r, "units");   /* "1:100:200,2:50:300,..." */
        std::vector<WFSCDMCASHUNIT> tmp;
        std::istringstream is(units); std::string cell;
        while (std::getline(is, cell, ',')) {
            int num = 0, denom = 0; long count = 0;
            if (std::sscanf(cell.c_str(), "%d:%d:%ld", &num, &denom, &count) == 3) {
                WFSCDMCASHUNIT u; std::memset(&u, 0, sizeof(u));
                u.usNumber = (USHORT)num; std::strcpy(u.cCurrencyID, "USD");
                u.ulValue = (ULONG)denom; u.ulCount = (ULONG)count;
                u.usStatus = count == 0 ? WFS_CDM_STATCUEMPTY : count < 20 ? WFS_CDM_STATCULOW : WFS_CDM_STATCUOK;
                tmp.push_back(u);
            }
        }
        LPWFSRESULT res;
        LPWFSCDMCUINFO info = (LPWFSCDMCUINFO)NewResult(&res, h, WFS_SUCCESS, WFS_INF_CDM_CASH_UNIT_INFO, sizeof(WFSCDMCUINFO));
        if (!info) return WFS_ERR_INTERNAL_ERROR;
        USHORT n = (USHORT)tmp.size();
        LPWFSCDMCASHUNIT arr = NULL;
        if (n && WFMAllocateMore((ULONG)(n * sizeof(WFSCDMCASHUNIT)), res, (LPVOID*)&arr) != WFS_SUCCESS) {
            WFSFreeResult(res); return WFS_ERR_INTERNAL_ERROR;
        }
        for (USHORT i = 0; i < n; ++i) arr[i] = tmp[i];
        info->usCount = n; info->lpList = arr;
        *out = res; return WFS_SUCCESS;
    }

    HRESULT cmdDispense(HSERVICE h, LPWFSCDMDISPENSE req, LPWFSRESULT* out) {
        if (!req) return WFS_ERR_INVALID_POINTER;
        ManagerPostEvent(h, WFS_EXECUTE_EVENTS, WFS_EXEE_CDM_DELAYEDDISPENSE, 0, 0);
        /* tell the firmware the current physical-security state (works cross-process) */
        bool sec = labstate::secure();
        std::string body = "DISPENSE amount=" + std::to_string((unsigned long)req->ulAmount) + " secure=" + (sec ? "1" : "0");
        if (!sec) {
            std::string why = labstate::insecureReason();
            body += std::string(" why=") + (why == "safe door open" ? "safe_door_open" : why == "cabinet open" ? "cabinet_open" : "tamper");
        }
        std::string r = bus(body);
        if (firstTok(r) != "OK") return fail(h, WFS_CMD_CDM_DISPENSE, out, mapErr(r),
                                             ("dispense rejected by firmware: " + arg(r, "msg")).c_str());

        /* success: build the denomination result from the firmware's mix */
        LPWFSRESULT res;
        LPWFSCDMDENOMINATION d = (LPWFSCDMDENOMINATION)NewResult(&res, h, WFS_SUCCESS, WFS_CMD_CDM_DISPENSE, sizeof(WFSCDMDENOMINATION));
        if (!d) return WFS_ERR_INTERNAL_ERROR;
        std::strcpy(d->cCurrencyID, req->cCurrencyID[0] ? req->cCurrencyID : "USD");
        d->ulAmount = req->ulAmount; d->usCount = 0;
        std::istringstream is(arg(r, "mix")); std::string cell;   /* "50x1,20x1,10x1" */
        while (std::getline(is, cell, ',') && d->usCount < 8) {
            int denom = 0; long cnt = 0;
            if (std::sscanf(cell.c_str(), "%dx%ld", &denom, &cnt) == 2) {
                d->lpItems[d->usCount].ulValue = (ULONG)denom;
                d->lpItems[d->usCount].ulCount = (ULONG)cnt;
                d->usCount++;
                XfsLog("  [CDM-SP] dispensed %ld x USD%d\n", cnt, denom);
            }
        }
        /* threshold event if the firmware flagged a low cassette */
        std::string low = arg(r, "low");     /* "num:denom:count" */
        if (!low.empty()) {
            int num = 0, denom = 0; long count = 0;
            if (std::sscanf(low.c_str(), "%d:%d:%ld", &num, &denom, &count) == 3) {
                WFSCDMCASHUNIT cu; std::memset(&cu, 0, sizeof(cu));
                cu.usNumber = (USHORT)num; std::strcpy(cu.cCurrencyID, "USD");
                cu.ulValue = (ULONG)denom; cu.ulCount = (ULONG)count;
                cu.usStatus = count == 0 ? WFS_CDM_STATCUEMPTY : WFS_CDM_STATCULOW;
                ManagerPostEvent(h, WFS_USER_EVENTS, WFS_USRE_CDM_CASHUNITTHRESHOLD, &cu, sizeof(cu));
            }
        }
        *out = res; return WFS_SUCCESS;
    }

    HRESULT cmdPresent(HSERVICE h, LPWFSRESULT* out) {
        std::string r = bus("PRESENT");
        if (firstTok(r) != "OK") return fail(h, WFS_CMD_CDM_PRESENT, out, WFS_ERR_CDM_SHUTTERFAIL,
                                             "shutter fault — notes retracted to reject bin");
        XfsLog("  [CDM-SP] PRESENT: shutter opened, cash presented\n");
        LPWFSRESULT res; NewResult(&res, h, WFS_SUCCESS, WFS_CMD_CDM_PRESENT, 0); *out = res;
        ManagerPostEvent(h, WFS_SERVICE_EVENTS, WFS_SRVE_CDM_ITEMSTAKEN, 0, 0);
        return WFS_SUCCESS;
    }
};

} /* namespace */

ServiceProvider* CreateCdmSP() { return new CdmSP(); }
