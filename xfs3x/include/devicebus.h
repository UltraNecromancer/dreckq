// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * devicebus.h — the SP's connection to a device's firmware.
 * ---------------------------------------------------------------------------
 * A Service Provider talks to its device only through DeviceBus::transceive().
 * If LAB_FIRMWARE=host:port is set and reachable, frames go over a socket to a
 * separate firmware PROCESS (the faithful "SP <-> silicon over a bus" topology);
 * otherwise they go to the in-process firmware passed as a fallback. If the
 * socket drops mid-session it transparently falls back, so nothing wedges.
 */
#ifndef DEVICEBUS_H
#define DEVICEBUS_H
#include <string>
#include <functional>

class DeviceBus {
public:
    /* dev = "CDM"/"IDC"/"PIN"/"PTR"; local = the in-process firmware transceive */
    DeviceBus(const std::string& dev, std::function<std::string(const std::string&)> local);
    ~DeviceBus();

    std::string transceive(const std::string& frame);
    bool overSocket() const { return fd_ >= 0; }
    const std::string& where() const { return where_; }   /* "process 127.0.0.1:9600" or "in-process" */

private:
    std::string dev_, where_;
    std::function<std::string(const std::string&)> local_;
    int fd_;
};

/* Convenience wrapper an SP holds: frames a command, logs it, transceives over
 * the DeviceBus, logs + returns the reply body. */
class SpBus {
public:
    SpBus(const std::string& dev, std::function<std::string(const std::string&)> local);
    std::string txn(const std::string& body);
private:
    DeviceBus bus_;
    long seq_;
};

#endif /* DEVICEBUS_H */
