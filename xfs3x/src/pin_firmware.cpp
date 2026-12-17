// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * pin_firmware.cpp — EPP firmware (see pin_firmware.h).
 * ---------------------------------------------------------------------------
 * The secure module. The clear PIN, the PIN Encryption Key, and the clear PIN
 * block live ONLY here (as in tamper-responsive memory on real hardware) and
 * never cross the bus — only the digit count and the CIPHERTEXT block do.
 */
#include "pin_firmware.h"
#include "busframe.h"
#include "labstate.h"
#include "spi.h"
#include <cstdlib>
#include <cstring>
#include <string>

PinFirmware& pinFirmware() { static PinFirmware fw; return fw; }

/* ---- EPP-internal PIN-block crypto (never leaves the module) ------------ */
namespace {
int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}
void buildIso0ClearBlock(const char* pin, const char* pan, unsigned char out[8]) {
    char pinF[17], panF[17];
    int plen = (int)std::strlen(pin);
    pinF[0] = '0'; pinF[1] = "0123456789ABCDEF"[plen];
    for (int i = 0; i < 14; ++i) pinF[2 + i] = (i < plen) ? pin[i] : 'F';
    pinF[16] = 0;
    std::string digits(pan, (std::strlen(pan) > 0) ? std::strlen(pan) - 1 : 0);
    std::string r12 = digits.size() >= 12 ? digits.substr(digits.size() - 12)
                                          : std::string(12 - digits.size(), '0') + digits;
    panF[0] = panF[1] = panF[2] = panF[3] = '0';
    for (int i = 0; i < 12; ++i) panF[4 + i] = r12[i];
    panF[16] = 0;
    for (int i = 0; i < 8; ++i)
        out[i] = (unsigned char)(((hexNibble(pinF[2*i]) ^ hexNibble(panF[2*i])) << 4)
                                | (hexNibble(pinF[2*i+1]) ^ hexNibble(panF[2*i+1])));
}
void eppEncrypt(unsigned char blk[8], const unsigned char pek[8]) {
    for (int i = 0; i < 8; ++i) blk[i] = (unsigned char)((blk[i] ^ pek[i]) + 0x11);
}
std::string toHex(const unsigned char* b, int n) {
    static const char* H = "0123456789ABCDEF"; std::string s;
    for (int i = 0; i < n; ++i) { s += H[b[i] >> 4]; s += H[b[i] & 0xF]; }
    return s;
}
}

PinFirmware::PinFirmware() : fault_(labstate::FAULT_NONE), lastDigits_(0) {
    const char* e = std::getenv("LAB_FAULT_PIN"); if (e && *e) fault_ = labstate::parseFault(e);
    XfsLog("  [PIN-FW] boot: LabEPP-3 fw 2.0.1 serial EPP-SN-000078 (keys loaded)\n");
}

std::string PinFirmware::handle(const std::string& body) {
    std::string o = busframe::op(body);
    if (o == "IDENT")  return "OK model=LabEPP-3 fw=2.0.1 serial=EPP-SN-000078";
    if (o == "STATUS") return std::string("OK enc=ready keys=loaded fault=") + std::to_string(fault_);
    if (o == "GETPIN") {
        int mx = std::atoi(busframe::arg(body, "max").c_str()); if (mx <= 0) mx = 4;
        lastDigits_ = mx;
        XfsLog("  [PIN-FW] %d digits entered on the secure keypad (clear PIN stays in the module)\n", mx);
        return "OK digits=" + std::to_string(mx);
    }
    if (o == "PINBLOCK") {
        /* these three exist ONLY inside the module and never cross the bus */
        const char* clearPin = "1234";
        const char* pan      = "4000000000000000";
        static const unsigned char PEK[8] = { 0x31, 0x8F, 0x2C, 0xA7, 0x5E, 0x90, 0xD3, 0x46 };
        unsigned char blk[8];
        buildIso0ClearBlock(clearPin, pan, blk);
        eppEncrypt(blk, PEK);                         /* enciphered in-module */
        XfsLog("  [PIN-FW] ISO-9564 Format-0 block formed and enciphered in-module; only ciphertext leaves\n");
        return "OK len=8 format=ISO-0 blk=" + toHex(blk, 8);   /* CIPHERTEXT only */
    }
    if (o == "SETFAULT") { fault_ = std::atoi(busframe::arg(body, "code").c_str()); return "OK"; }
    if (o == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    return "ERR code=99 msg=bad_opcode";
}

std::string PinFirmware::transceive(const std::string& frame) {
    long s; std::string b;
    if (!busframe::parse(frame, s, b)) return busframe::build(0, "NAK code=99 msg=crc");
    return busframe::build(s, handle(b));
}
