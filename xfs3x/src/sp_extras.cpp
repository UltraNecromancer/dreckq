// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * sp_extras.cpp — four more simulated Service Providers:
 *   CIM (cash-in / recycler), PTR (receipt printer), DEP (depository), CAM (camera).
 * Each follows the same ServiceProvider contract as the CDM/PIN/IDC/SIU SPs.
 */
#include "spi.h"
#include "xfs_cim.h"
#include "xfs_ptr.h"
#include "xfs_dep.h"
#include "xfs_cam.h"
#include "ptr_firmware.h"
#include "extras_firmware.h"
#include "devicebus.h"
#include "busframe.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

namespace {

/* ---------------- CIM: cash-in / recycler (protocol translator) ---------------- */
class CimSP : public ServiceProvider {
    SpBus bus_{ "CIM", [](const std::string& f) { return cimFirmware().transceive(f); } };
public:
    const char* deviceClass() const { return "CIM"; }
    HRESULT open()  { XfsLog("  [CIM-SP] connected to firmware: %s\n", bus_.txn("IDENT").c_str()); return WFS_SUCCESS; }
    HRESULT close() { std::printf("  [CIM-SP] closed\n"); return WFS_SUCCESS; }

    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_CIM_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        std::string r = bus_.txn("STATUS");
        LPWFSRESULT res; LPWFSCIMSTATUS s = (LPWFSCIMSTATUS)NewResult(&res, h, WFS_SUCCESS, cat, sizeof(WFSCIMSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        s->fwDevice = WFS_CIM_DEVONLINE;
        s->ulEscrowCents    = (ULONG)std::atol(busframe::arg(r, "escrow").c_str());
        s->ulDepositedCents = (ULONG)std::atol(busframe::arg(r, "deposited").c_str());
        std::strncpy(s->szExtra, "cash-in module online (LabCIM-500)", sizeof(s->szExtra) - 1);
        *out = res; return WFS_SUCCESS;
    }
    HRESULT execute(HSERVICE h, DWORD cmd, void* data, LPWFSRESULT* out) {
        std::string r;
        switch (cmd) {
        case WFS_CMD_CIM_CASH_IN_START: r = bus_.txn("START"); break;
        case WFS_CMD_CIM_CASH_IN: {
            LPWFSCIMCASHIN in = (LPWFSCIMCASHIN)data;
            r = bus_.txn("CASHIN amount=" + std::to_string(in ? (unsigned long)in->ulAmount : 0));
            if (busframe::op(r) != "OK") { LPWFSRESULT res; NewResult(&res, h, WFS_ERR_INTERNAL_ERROR, cmd, 0); *out = res; return WFS_ERR_INTERNAL_ERROR; }
            break; }
        case WFS_CMD_CIM_CASH_IN_END:      r = bus_.txn("END"); break;
        case WFS_CMD_CIM_CASH_IN_ROLLBACK: r = bus_.txn("ROLLBACK"); break;
        default: return WFS_ERR_UNSUPP_COMMAND;
        }
        LPWFSRESULT res; NewResult(&res, h, WFS_SUCCESS, cmd, 0); *out = res; return WFS_SUCCESS;
    }
};

/* ---------------- PTR: receipt printer ---------------- */
/* PTR is now a protocol translator over the receipt-printer FIRMWARE. The
 * firmware owns the paper + cutter; the SP keeps the receipt text (that's app
 * data, not the mechanism) and asks the firmware to run the print/cut. */
class PtrSP : public ServiceProvider {
public:
    const char* deviceClass() const { return "PTR"; }
    HRESULT open() { XfsLog("  [PTR-SP] connected to firmware: %s\n", bus("IDENT").c_str()); return WFS_SUCCESS; }
    HRESULT close() { std::printf("  [PTR-SP] closed\n"); return WFS_SUCCESS; }
    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_PTR_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        std::string r = bus("STATUS");
        LPWFSRESULT res; LPWFSPTRSTATUS s = (LPWFSPTRSTATUS)NewResult(&res, h, WFS_SUCCESS, cat, sizeof(WFSPTRSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        std::string paper = busframe::arg(r, "paper");
        s->fwDevice = WFS_PTR_DEVONLINE;
        s->fwPaper = paper == "out" ? WFS_PTR_PAPEROUT : paper == "low" ? WFS_PTR_PAPERLOW : WFS_PTR_PAPEROK;
        std::snprintf(s->szExtra, sizeof(s->szExtra), "printer online, paper %s (LabPTR-80)", paper.empty() ? "ok" : paper.c_str());
        *out = res; return WFS_SUCCESS;
    }
    HRESULT execute(HSERVICE h, DWORD cmd, void* data, LPWFSRESULT* out) {
        if (cmd == WFS_CMD_PTR_PRINT_FORM) {
            LPWFSPTRPRINT p = (LPWFSPTRPRINT)data;
            const char* text = p ? p->szText : "(blank)";
            std::string r = bus("PRINT len=" + std::to_string((int)std::strlen(text)));
            if (busframe::op(r) != "OK") {
                XfsLog("  [PTR-SP] PRINT FAILED: %s\n", busframe::arg(r, "msg").c_str());
                LPWFSRESULT res; NewResult(&res, h, WFS_ERR_PTR_NOPAPER, cmd, 0); *out = res; return WFS_ERR_PTR_NOPAPER;
            }
            std::printf("  [PTR-SP] --- RECEIPT ---\n%s\n  [PTR-SP] ---------------\n", text);
        } else if (cmd == WFS_CMD_PTR_CONTROL_MEDIA) {
            bus("CUT");
            std::printf("  [PTR-SP] receipt cut and presented\n");
        } else return WFS_ERR_UNSUPP_COMMAND;
        LPWFSRESULT res; NewResult(&res, h, WFS_SUCCESS, cmd, 0); *out = res; return WFS_SUCCESS;
    }
private:
    long seq_ = 0;
    DeviceBus bus_{ "PTR", [](const std::string& f) { return ptrFirmware().transceive(f); } };
    std::string bus(const std::string& body) {
        std::string req = busframe::build(++seq_, body);
        XfsLog("  [bus >>] %s\n", req.c_str());
        std::string resp = bus_.transceive(req);
        XfsLog("  [bus <<] %s\n", resp.c_str());
        long s; std::string rb;
        if (!busframe::parse(resp, s, rb)) return "NAK code=99 msg=frame";
        return rb;
    }
};

/* ---------------- DEP: depository (protocol translator) ---------------- */
class DepSP : public ServiceProvider {
    SpBus bus_{ "DEP", [](const std::string& f) { return depFirmware().transceive(f); } };
public:
    const char* deviceClass() const { return "DEP"; }
    HRESULT open()  { XfsLog("  [DEP-SP] connected to firmware: %s\n", bus_.txn("IDENT").c_str()); return WFS_SUCCESS; }
    HRESULT close() { std::printf("  [DEP-SP] closed\n"); return WFS_SUCCESS; }
    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_DEP_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        std::string r = bus_.txn("STATUS");
        LPWFSRESULT res; LPWFSDEPSTATUS s = (LPWFSDEPSTATUS)NewResult(&res, h, WFS_SUCCESS, cat, sizeof(WFSDEPSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        s->fwDevice = WFS_DEP_DEVONLINE; s->ulEnvDeposited = (ULONG)std::atol(busframe::arg(r, "count").c_str());
        std::strncpy(s->szExtra, "depository online (LabDEP-10)", sizeof(s->szExtra) - 1);
        *out = res; return WFS_SUCCESS;
    }
    HRESULT execute(HSERVICE h, DWORD cmd, void*, LPWFSRESULT* out) {
        switch (cmd) {
        case WFS_CMD_DEP_ENTRY: {
            std::string r = bus_.txn("ENTRY");
            if (busframe::op(r) != "OK") { LPWFSRESULT res; NewResult(&res, h, WFS_ERR_INTERNAL_ERROR, cmd, 0); *out = res; return WFS_ERR_INTERNAL_ERROR; }
            break; }
        case WFS_CMD_DEP_DISPENSE: {
            std::string r = bus_.txn("DISPENSE");
            if (busframe::op(r) != "OK") { LPWFSRESULT res; NewResult(&res, h, WFS_ERR_INTERNAL_ERROR, cmd, 0); *out = res; return WFS_ERR_INTERNAL_ERROR; }
            break; }
        case WFS_CMD_DEP_RETRACT: {
            std::string r = bus_.txn("RETRACT");
            if (busframe::op(r) != "OK") { LPWFSRESULT res; NewResult(&res, h, WFS_ERR_INTERNAL_ERROR, cmd, 0); *out = res; return WFS_ERR_INTERNAL_ERROR; }
            break; }
        default: return WFS_ERR_UNSUPP_COMMAND;
        }
        LPWFSRESULT res; NewResult(&res, h, WFS_SUCCESS, cmd, 0); *out = res; return WFS_SUCCESS;
    }
};

/* ---------------- CAM: camera (protocol translator) ---------------- */
class CamSP : public ServiceProvider {
    SpBus bus_{ "CAM", [](const std::string& f) { return camFirmware().transceive(f); } };
public:
    const char* deviceClass() const { return "CAM"; }
    HRESULT open()  { XfsLog("  [CAM-SP] connected to firmware: %s\n", bus_.txn("IDENT").c_str()); return WFS_SUCCESS; }
    HRESULT close() { std::printf("  [CAM-SP] closed\n"); return WFS_SUCCESS; }
    HRESULT getInfo(HSERVICE h, DWORD cat, void*, LPWFSRESULT* out) {
        if (cat != WFS_INF_CAM_STATUS) return WFS_ERR_UNSUPP_CATEGORY;
        std::string r = bus_.txn("STATUS");
        LPWFSRESULT res; LPWFSCAMSTATUS s = (LPWFSCAMSTATUS)NewResult(&res, h, WFS_SUCCESS, cat, sizeof(WFSCAMSTATUS));
        if (!s) return WFS_ERR_INTERNAL_ERROR;
        s->fwDevice = WFS_CAM_DEVONLINE; s->ulPictures = (ULONG)std::atol(busframe::arg(r, "images").c_str());
        std::strncpy(s->szExtra, "camera online (LabCAM-2)", sizeof(s->szExtra) - 1);
        *out = res; return WFS_SUCCESS;
    }
    HRESULT execute(HSERVICE h, DWORD cmd, void*, LPWFSRESULT* out) {
        if (cmd != WFS_CMD_CAM_TAKE_PICTURE) return WFS_ERR_UNSUPP_COMMAND;
        bus_.txn("CAPTURE");
        LPWFSRESULT res; NewResult(&res, h, WFS_SUCCESS, cmd, 0); *out = res; return WFS_SUCCESS;
    }
};

} /* namespace */

ServiceProvider* CreateCimSP() { return new CimSP(); }
ServiceProvider* CreatePtrSP() { return new PtrSP(); }
ServiceProvider* CreateDepSP() { return new DepSP(); }
ServiceProvider* CreateCamSP() { return new CamSP(); }
