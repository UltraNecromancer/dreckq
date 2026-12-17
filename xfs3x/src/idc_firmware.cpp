// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/* idc_firmware.cpp — card-reader firmware (see idc_firmware.h). */
#include "idc_firmware.h"
#include "busframe.h"
#include "labstate.h"
#include "spi.h"
#include <cstdlib>
#include <string>

IdcFirmware& idcFirmware() { static IdcFirmware fw; return fw; }

IdcFirmware::IdcFirmware() : fault_(labstate::FAULT_NONE), retained_(0),
    track2_(";4000000000000000=30091010000000000000?") {   /* TEST track — fake PAN */
    const char* e = std::getenv("LAB_FAULT_IDC"); if (e && *e) fault_ = labstate::parseFault(e);
    XfsLog("  [IDC-FW] boot: LabIDC-200 fw 1.1.0 serial IDC-SN-000045\n");
}

std::string IdcFirmware::handle(const std::string& body) {
    std::string o = busframe::op(body);
    if (o == "IDENT")  return "OK model=LabIDC-200 fw=1.1.0 serial=IDC-SN-000045";
    if (o == "STATUS") return std::string("OK media=present fault=") + std::to_string(fault_);
    if (o == "READ") {
        if (fault_ == labstate::FAULT_JAM) return "ERR code=1 msg=card_jam";
        XfsLog("  [IDC-FW] magnetic head read track 2\n");
        return "OK track2=" + track2_ + " mode=contact";
    }
    if (o == "TAP") {   /* contactless / NFC field read */
        XfsLog("  [IDC-FW] contactless field energized — NFC tap read\n");
        return "OK track2=" + track2_ + " mode=contactless";
    }
    if (o == "EJECT") {
        if (fault_ == labstate::FAULT_JAM) return "ERR code=1 msg=card_jam";
        XfsLog("  [IDC-FW] transport returned the card\n");
        return "OK";
    }
    if (o == "RETAIN") { retained_++; XfsLog("  [IDC-FW] card captured to bin (total %ld)\n", retained_);
                         return "OK retained=" + std::to_string(retained_); }
    if (o == "SETFAULT") { fault_ = std::atoi(busframe::arg(body, "code").c_str()); return "OK"; }
    if (o == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    return "ERR code=99 msg=bad_opcode";
}

std::string IdcFirmware::transceive(const std::string& frame) {
    long s; std::string b;
    if (!busframe::parse(frame, s, b)) return busframe::build(0, "NAK code=99 msg=crc");
    return busframe::build(s, handle(b));
}
