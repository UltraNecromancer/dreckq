/*
 * sp_pin.cpp — PIN keypad / encryptor (EPP) Service Provider (protocol translator)
 * ---------------------------------------------------------------------------
 * The SP no longer holds any PIN internals. It asks the EPP FIRMWARE
 * (pin_firmware.h) — the secure module — over the device bus. GET_PIN returns
 * only the DIGIT COUNT; GET_PINBLOCK returns only the CIPHERTEXT block. The
 * clear PIN and keys live in the firmware and never cross the bus.
 */
#include "spi.h"
#include "xfs_pin.h"
#include "pin_firmware.h"
#include "devicebus.h"
#include "busframe.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}

class PinSP : public ServiceProvider {
public:
    const char* deviceClass() const { return "PIN"; }
    HRESULT open() { XfsLog("  [PIN-SP] connected to firmware: %s\n", bus("IDENT").c_str()); return WFS_SUCCESS; }
    HRESULT close() { std::printf("  [PIN-SP] closed\n"); return WFS_SUCCESS; }

    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_PIN_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        std::string r = bus("STATUS");
        LPWFSRESULT res;
        LPWFSPINSTATUS s = (LPWFSPINSTATUS)NewResult(&res, h, WFS_SUCCESS, WFS_INF_PIN_STATUS, sizeof(WFSPINSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        s->fwDevice = 0; s->fwEncStat = 0;
        std::strncpy(s->szExtra, "EPP online, keys loaded (LabEPP-3)", sizeof(s->szExtra) - 1);
        *out = res; return WFS_SUCCESS;
    }

    HRESULT execute(HSERVICE h, DWORD cmd, void* data, LPWFSRESULT* out) {
        switch (cmd) {
        case WFS_CMD_PIN_GET_PIN: {
            LPWFSPINGETPIN req = (LPWFSPINGETPIN)data;
            USHORT want = req && req->usMaxLen ? req->usMaxLen : 4;
            std::string r = bus("GETPIN max=" + std::to_string((unsigned)want));
            LPWFSRESULT res;
            LPWFSPINENTRY e = (LPWFSPINENTRY)NewResult(&res, h, WFS_SUCCESS, WFS_CMD_PIN_GET_PIN, sizeof(WFSPINENTRY));
            if (!e) return WFS_ERR_INTERNAL_ERROR;
            e->usDigits = (USHORT)std::atoi(busframe::arg(r, "digits").c_str());
            e->wCompletion = 1;
            *out = res; return WFS_SUCCESS;
        }
        case WFS_CMD_PIN_GET_PINBLOCK: {
            std::string r = bus("PINBLOCK");
            LPWFSRESULT res;
            LPWFSPINBLOCK b = (LPWFSPINBLOCK)NewResult(&res, h, WFS_SUCCESS, WFS_CMD_PIN_GET_PINBLOCK, sizeof(WFSPINBLOCK));
            if (!b) return WFS_ERR_INTERNAL_ERROR;
            std::string hex = busframe::arg(r, "blk");               /* CIPHERTEXT from the EPP */
            int n = 0;
            for (size_t i = 0; i + 1 < hex.size() && n < 8; i += 2)
                b->lpbPinBlock[n++] = (unsigned char)((hexNibble(hex[i]) << 4) | hexNibble(hex[i + 1]));
            b->ulPinBlockLen = (ULONG)n;
            std::string fmt = busframe::arg(r, "format");
            std::strncpy(b->szFormat, fmt.empty() ? "ISO-0" : fmt.c_str(), sizeof(b->szFormat) - 1);
            *out = res; return WFS_SUCCESS;
        }
        default: return WFS_ERR_UNSUPP_COMMAND;
        }
    }

private:
    long seq_ = 0;
    DeviceBus bus_{ "PIN", [](const std::string& f) { return pinFirmware().transceive(f); } };

    std::string bus(const std::string& body) {
        std::string req = busframe::build(++seq_, body);
        XfsLog("  [bus >>] %s\n", req.c_str());
        std::string resp = bus_.transceive(req);
        XfsLog("  [bus <<] %s\n", resp.c_str());
        long s; std::string rbody;
        if (!busframe::parse(resp, s, rbody)) return "NAK code=99 msg=frame";
        return rbody;
    }
};

} /* namespace */

ServiceProvider* CreatePinSP() { return new PinSP(); }
