// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/* extras_firmware.cpp — CIM / DEP / CAM firmware (see extras_firmware.h). */
#include "extras_firmware.h"
#include "busframe.h"
#include "labstate.h"
#include "spi.h"
#include <cstdlib>
#include <string>

/* ---- CIM (cash-in / recycler) ------------------------------------------ */
CimFirmware& cimFirmware() { static CimFirmware fw; return fw; }
CimFirmware::CimFirmware() : escrow_(0), deposited_(0), fault_(labstate::FAULT_NONE) {
    const char* e = std::getenv("LAB_FAULT_CIM"); if (e && *e) fault_ = labstate::parseFault(e);
    XfsLog("  [CIM-FW] boot: LabCIM-500 fw 1.2.0 serial CIM-SN-000201\n");
}
std::string CimFirmware::handle(const std::string& body) {
    std::string o = busframe::op(body);
    if (o == "IDENT")  return "OK model=LabCIM-500 fw=1.2.0 serial=CIM-SN-000201";
    if (o == "STATUS") return "OK escrow=" + std::to_string(escrow_) + " deposited=" + std::to_string(deposited_)
                              + " fault=" + std::to_string(fault_);
    if (o == "START")  { escrow_ = 0; XfsLog("  [CIM-FW] deposit session started\n"); return "OK"; }
    if (o == "CASHIN") {
        if (fault_ == labstate::FAULT_JAM) return "ERR code=1 msg=note_jam";
        escrow_ += std::atol(busframe::arg(body, "amount").c_str());
        XfsLog("  [CIM-FW] notes validated, escrow $%ld\n", escrow_);
        return "OK escrow=" + std::to_string(escrow_);
    }
    if (o == "END")    { deposited_ += escrow_; long t = escrow_; escrow_ = 0;
                         XfsLog("  [CIM-FW] escrow stacked to vault ($%ld; session total $%ld)\n", t, deposited_);
                         return "OK deposited=" + std::to_string(deposited_); }
    if (o == "ROLLBACK") { long r = escrow_; escrow_ = 0;
                           XfsLog("  [CIM-FW] escrow returned to customer ($%ld)\n", r);
                           return "OK returned=" + std::to_string(r); }
    if (o == "SETFAULT") { fault_ = std::atoi(busframe::arg(body, "code").c_str()); return "OK"; }
    if (o == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    return "ERR code=99 msg=bad_opcode";
}
std::string CimFirmware::transceive(const std::string& frame) {
    long s; std::string b;
    if (!busframe::parse(frame, s, b)) return busframe::build(0, "NAK code=99 msg=crc");
    return busframe::build(s, handle(b));
}

/* ---- DEP (depository) -------------------------------------------------- */
DepFirmware& depFirmware() { static DepFirmware fw; return fw; }
DepFirmware::DepFirmware() : count_(0), fault_(labstate::FAULT_NONE) {
    const char* e = std::getenv("LAB_FAULT_DEP"); if (e && *e) fault_ = labstate::parseFault(e);
    XfsLog("  [DEP-FW] boot: LabDEP-10 fw 1.0.2 serial DEP-SN-000310\n");
}
std::string DepFirmware::handle(const std::string& body) {
    std::string o = busframe::op(body);
    if (o == "IDENT")  return "OK model=LabDEP-10 fw=1.0.2 serial=DEP-SN-000310";
    if (o == "STATUS") return "OK count=" + std::to_string(count_) + " fault=" + std::to_string(fault_);
    if (o == "ENTRY")  { if (fault_ == labstate::FAULT_JAM) return "ERR code=1 msg=deposit_jam";
                         count_++; XfsLog("  [DEP-FW] envelope pulled into the safe (total %ld)\n", count_);
                         return "OK count=" + std::to_string(count_); }
    if (o == "DISPENSE") { if (fault_ == labstate::FAULT_JAM) return "ERR code=1 msg=deposit_jam";
                           XfsLog("  [DEP-FW] blank envelope dispensed to customer\n"); return "OK"; }
    if (o == "RETRACT") { if (fault_ == labstate::FAULT_JAM) return "ERR code=1 msg=deposit_jam";
                          XfsLog("  [DEP-FW] uncollected media retracted to the bin\n"); return "OK"; }
    if (o == "SETFAULT") { fault_ = std::atoi(busframe::arg(body, "code").c_str()); return "OK"; }
    if (o == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    return "ERR code=99 msg=bad_opcode";
}
std::string DepFirmware::transceive(const std::string& frame) {
    long s; std::string b;
    if (!busframe::parse(frame, s, b)) return busframe::build(0, "NAK code=99 msg=crc");
    return busframe::build(s, handle(b));
}

/* ---- CAM (camera) ------------------------------------------------------ */
CamFirmware& camFirmware() { static CamFirmware fw; return fw; }
CamFirmware::CamFirmware() : images_(0), fault_(labstate::FAULT_NONE) {
    XfsLog("  [CAM-FW] boot: LabCAM-2 fw 3.1.0 serial CAM-SN-000420\n");
}
std::string CamFirmware::handle(const std::string& body) {
    std::string o = busframe::op(body);
    if (o == "IDENT")   return "OK model=LabCAM-2 fw=3.1.0 serial=CAM-SN-000420";
    if (o == "STATUS")  return "OK images=" + std::to_string(images_) + " fault=" + std::to_string(fault_);
    if (o == "CAPTURE") { images_++; XfsLog("  [CAM-FW] security image captured (#%ld)\n", images_);
                          return "OK image=" + std::to_string(images_); }
    if (o == "SETFAULT") { fault_ = std::atoi(busframe::arg(body, "code").c_str()); return "OK"; }
    if (o == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    return "ERR code=99 msg=bad_opcode";
}
std::string CamFirmware::transceive(const std::string& frame) {
    long s; std::string b;
    if (!busframe::parse(frame, s, b)) return busframe::build(0, "NAK code=99 msg=crc");
    return busframe::build(s, handle(b));
}
