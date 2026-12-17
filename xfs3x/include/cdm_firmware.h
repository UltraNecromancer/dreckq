// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * cdm_firmware.h — a simulated cash-dispenser FIRMWARE (embedded controller)
 * ---------------------------------------------------------------------------
 * Real ATM peripherals aren't just an SP: the SP talks a command protocol over a
 * USB/serial bus to the device's own firmware, which drives the mechanism and
 * owns the cassettes, NVRAM, self-test and faults. This models that firmware.
 *
 * The Service Provider talks to it ONLY through transceive(): a framed request
 * string in, a framed response string out — standing in for the bus. Because the
 * seam is a byte-in/byte-out protocol, transceive() could later be a socket to a
 * separate firmware *process* without changing the SP at all.
 *
 * Frame:  "<seq> <OPCODE> [k=v ...] *<crc16>"     (CRC covers everything before *)
 * Reply:  "<seq> OK [k=v ...] *<crc16>"  |  "<seq> ERR code=<n> msg=<t> *<crc16>"
 *         "<seq> NAK code=99 msg=crc *<crc16>"   (bus integrity failure)
 */
#ifndef CDM_FIRMWARE_H
#define CDM_FIRMWARE_H
#include <string>
#include <vector>

class CdmFirmware {
public:
    CdmFirmware();

    /* one bus transaction: framed request -> framed response */
    std::string transceive(const std::string& requestFrame);

    /* frame codec (shared with the SP so both sides agree) */
    static unsigned crc16(const std::string& s);
    static std::string buildFrame(long seq, const std::string& body);
    static bool parseFrame(const std::string& frame, long& seq, std::string& body); /* false on CRC fail */

    static const char* MODEL;
    static const char* FWVER;

private:
    struct Cass { int num; int denom; long count; long cap; };   /* cap = full capacity (for REFILL) */
    std::vector<Cass> cass_;
    int          fault_;      /* labstate FAULT_* (mechanism fault owned by firmware) */
    long         threshold_;
    std::string  serial_;

    void loadState();         /* NVRAM -> conf -> defaults */
    void saveNvram();
    std::string handle(const std::string& body);   /* dispatch by opcode */
    std::string doDispense(const std::string& body);
    std::string doCounts();
    std::string doStatus();
};

/* one physical dispenser per process (the firmware singleton) */
CdmFirmware& cdmFirmware();

#endif /* CDM_FIRMWARE_H */
