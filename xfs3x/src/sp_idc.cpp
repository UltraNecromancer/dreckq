// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * sp_idc.cpp — card-reader (IDC) Service Provider (protocol translator)
 * ---------------------------------------------------------------------------
 * Translates WFS commands into device-bus frames and talks to the IDC FIRMWARE
 * (idc_firmware.h) — over a socket to a firmware process if LAB_FIRMWARE is set,
 * else in-process. The firmware owns the transport, the card and jams.
 */
#include "spi.h"
#include "xfs_idc.h"
#include "idc_firmware.h"
#include "devicebus.h"
#include "busframe.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace {

class IdcSP : public ServiceProvider {
public:
    const char* deviceClass() const { return "IDC"; }

    HRESULT open() { XfsLog("  [IDC-SP] connected to firmware: %s\n", bus("IDENT").c_str()); return WFS_SUCCESS; }
    HRESULT close() { std::printf("  [IDC-SP] closed\n"); return WFS_SUCCESS; }

    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_IDC_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        std::string r = bus("STATUS");
        LPWFSRESULT res;
        LPWFSIDCSTATUS s = (LPWFSIDCSTATUS)NewResult(&res, h, WFS_SUCCESS, WFS_INF_IDC_STATUS, sizeof(WFSIDCSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        s->fwDevice = WFS_IDC_DEVONLINE;
        s->fwMedia  = busframe::arg(r, "media") == "present" ? WFS_IDC_MEDIAPRESENT : 0;
        std::strncpy(s->szExtra, "card reader (LabIDC-200)", sizeof(s->szExtra) - 1);
        *out = res; return WFS_SUCCESS;
    }

    HRESULT execute(HSERVICE h, DWORD cmd, void*, LPWFSRESULT* out) {
        switch (cmd) {
        case WFS_CMD_IDC_READ_RAW_DATA:    return readCard(h, out, "READ");
        case WFS_CMD_IDC_READ_CONTACTLESS: return readCard(h, out, "TAP");
        case WFS_CMD_IDC_EJECT_CARD: {
            std::string r = bus("EJECT");
            if (busframe::op(r) != "OK") return fail(h, cmd, out, WFS_ERR_IDC_MEDIAJAM, "eject jam");
            return simpleOk(h, cmd, out);
        }
        case WFS_CMD_IDC_RETAIN_CARD:
            XfsLog("  [IDC-SP] *** RETAIN: capturing the card ***\n");
            bus("RETAIN");
            return simpleOk(h, cmd, out);
        default: return WFS_ERR_UNSUPP_COMMAND;
        }
    }

private:
    long seq_ = 0;
    DeviceBus bus_{ "IDC", [](const std::string& f) { return idcFirmware().transceive(f); } };

    std::string bus(const std::string& body) {
        std::string req = busframe::build(++seq_, body);
        XfsLog("  [bus >>] %s\n", req.c_str());
        std::string resp = bus_.transceive(req);
        XfsLog("  [bus <<] %s\n", resp.c_str());
        long s; std::string rbody;
        if (!busframe::parse(resp, s, rbody)) return "NAK code=99 msg=frame";
        return rbody;
    }
    HRESULT simpleOk(HSERVICE h, DWORD cmd, LPWFSRESULT* out) {
        LPWFSRESULT r; NewResult(&r, h, WFS_SUCCESS, cmd, 0); *out = r; return WFS_SUCCESS;
    }
    HRESULT fail(HSERVICE h, DWORD cmd, LPWFSRESULT* out, HRESULT err, const char* why) {
        XfsLog("  [IDC-SP] command FAILED: %s (hr=%ld)\n", why, (long)err);
        LPWFSRESULT r; NewResult(&r, h, err, cmd, 0); *out = r; return err;
    }

    HRESULT readCard(HSERVICE h, LPWFSRESULT* out, const char* opcode) {
        std::string r = bus(opcode);
        DWORD cmd = std::string(opcode) == "TAP" ? WFS_CMD_IDC_READ_CONTACTLESS : WFS_CMD_IDC_READ_RAW_DATA;
        if (busframe::op(r) != "OK") return fail(h, cmd, out, WFS_ERR_IDC_MEDIAJAM, "card jam on read");
        LPWFSRESULT res;
        LPWFSIDCCARDDATA d = (LPWFSIDCCARDDATA)NewResult(&res, h, WFS_SUCCESS, cmd, sizeof(WFSIDCCARDDATA));
        if (!d) return WFS_ERR_INTERNAL_ERROR;
        std::string t2 = busframe::arg(r, "track2");
        d->wDataSource = WFS_IDC_TRACK2; d->wStatus = 0;
        std::strncpy(d->lpData, t2.c_str(), sizeof(d->lpData) - 1);
        d->ulDataLength = (ULONG)std::strlen(d->lpData);
        XfsLog("  [IDC-SP] %s -> track2 (%s)\n", cmd == WFS_CMD_IDC_READ_CONTACTLESS ? "CONTACTLESS" : "READ_RAW_DATA",
               busframe::arg(r, "mode").c_str());
        *out = res; return WFS_SUCCESS;
    }
};

} /* namespace */

ServiceProvider* CreateIdcSP() { return new IdcSP(); }
