/* extras_firmware.h — firmware for the cash-acceptor, depository and camera. */
#ifndef EXTRAS_FIRMWARE_H
#define EXTRAS_FIRMWARE_H
#include <string>

class CimFirmware {   /* cash-in / recycler: owns escrow + the stacker */
public: CimFirmware(); std::string transceive(const std::string& frame);
private: long escrow_, deposited_; int fault_; std::string handle(const std::string&);
};
class DepFirmware {   /* depository: owns the envelope safe */
public: DepFirmware(); std::string transceive(const std::string& frame);
private: long count_; int fault_; std::string handle(const std::string&);
};
class CamFirmware {   /* camera: owns the image store */
public: CamFirmware(); std::string transceive(const std::string& frame);
private: long images_; int fault_; std::string handle(const std::string&);
};

CimFirmware& cimFirmware();
DepFirmware& depFirmware();
CamFirmware& camFirmware();

#endif /* EXTRAS_FIRMWARE_H */
