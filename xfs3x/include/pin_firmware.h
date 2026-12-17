// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/* pin_firmware.h — encrypting PIN pad (EPP) firmware. The clear PIN never leaves it. */
#ifndef PIN_FIRMWARE_H
#define PIN_FIRMWARE_H
#include <string>
class PinFirmware {
public:
    PinFirmware();
    std::string transceive(const std::string& frame);
private:
    int fault_; int lastDigits_;
    std::string handle(const std::string& body);
};
PinFirmware& pinFirmware();
#endif
