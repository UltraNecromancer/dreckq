// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/* ptr_firmware.cpp — receipt-printer firmware (see ptr_firmware.h). */
#include "ptr_firmware.h"
#include "busframe.h"
#include "labstate.h"
#include "spi.h"
#include <cstdlib>
#include <string>

PtrFirmware& ptrFirmware() { static PtrFirmware fw; return fw; }

PtrFirmware::PtrFirmware() : fault_(labstate::FAULT_NONE) {
    const char* e = std::getenv("LAB_FAULT_PTR"); if (e && *e) fault_ = labstate::parseFault(e);
    XfsLog("  [PTR-FW] boot: LabPTR-80 fw 1.0.5 serial PTR-SN-000102\n");
}

std::string PtrFirmware::handle(const std::string& body) {
    std::string o = busframe::op(body);
    if (o == "IDENT")  return "OK model=LabPTR-80 fw=1.0.5 serial=PTR-SN-000102";
    if (o == "STATUS") return std::string("OK paper=") + (fault_ == labstate::FAULT_PAPER_OUT ? "out" : "ok")
                              + " fault=" + std::to_string(fault_);
    if (o == "PRINT") {
        if (fault_ == labstate::FAULT_PAPER_OUT) return "ERR code=2 msg=paper_out";
        XfsLog("  [PTR-FW] thermal head printed %s bytes\n", busframe::arg(body, "len").c_str());
        return "OK";
    }
    if (o == "CUT") { XfsLog("  [PTR-FW] cutter actuated, receipt presented\n"); return "OK"; }
    if (o == "SETFAULT") { fault_ = std::atoi(busframe::arg(body, "code").c_str()); return "OK"; }
    if (o == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    return "ERR code=99 msg=bad_opcode";
}

std::string PtrFirmware::transceive(const std::string& frame) {
    long s; std::string b;
    if (!busframe::parse(frame, s, b)) return busframe::build(0, "NAK code=99 msg=crc");
    return busframe::build(s, handle(b));
}
