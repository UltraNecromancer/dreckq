// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/* idc_firmware.h — card-reader (IDC) firmware. Owns the head/transport + jams. */
#ifndef IDC_FIRMWARE_H
#define IDC_FIRMWARE_H
#include <string>
class IdcFirmware {
public:
    IdcFirmware();
    std::string transceive(const std::string& frame);
private:
    int fault_; long retained_; std::string track2_;
    std::string handle(const std::string& body);
};
IdcFirmware& idcFirmware();
#endif
