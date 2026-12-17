// free signals: https://194-242-56-10.sslip.io/m/gh
/* devicebus.cpp — SP<->firmware bus: socket to a firmware process, or in-process. */
#include "devicebus.h"
#include "busnet.h"
#include "busframe.h"
#include "spi.h"
#include <cstdlib>
#include <cstring>

/* LAB_FIRMWARE = "host:port" selects a firmware process for all devices. */
static bool firmwareEndpoint(std::string& host, int& port) {
    const char* e = std::getenv("LAB_FIRMWARE");
    if (!e || !*e) return false;
    std::string s = e; size_t c = s.find(':');
    if (c == std::string::npos) return false;
    host = s.substr(0, c); port = std::atoi(s.substr(c + 1).c_str());
    return port > 0;
}

DeviceBus::DeviceBus(const std::string& dev, std::function<std::string(const std::string&)> local)
    : dev_(dev), where_("in-process"), local_(local), fd_(-1) {
    std::string host; int port;
    if (firmwareEndpoint(host, port)) {
        int fd = busnet::connectTo(host.c_str(), port);
        if (fd >= 0) {
            /* select which device firmware this connection wants */
            std::string ack;
            if (busnet::sendLine(fd, "HELLO " + dev_) && busnet::recvLine(fd, ack) && ack.substr(0, 2) == "OK") {
                fd_ = fd;
                where_ = "process " + host + ":" + std::to_string(port);
                XfsLog("  [%s-SP] device bus -> firmware %s\n", dev_.c_str(), where_.c_str());
            } else busnet::closeFd(fd);
        }
    }
    if (fd_ < 0) XfsLog("  [%s-SP] device bus -> in-process firmware\n", dev_.c_str());
}

DeviceBus::~DeviceBus() { if (fd_ >= 0) busnet::closeFd(fd_); }

std::string DeviceBus::transceive(const std::string& frame) {
    if (fd_ >= 0) {
        std::string reply;
        if (busnet::sendLine(fd_, frame) && busnet::recvLine(fd_, reply)) return reply;
        /* socket died — fall back to in-process so the session doesn't wedge */
        XfsLog("  [%s-SP] firmware link lost — falling back to in-process\n", dev_.c_str());
        busnet::closeFd(fd_); fd_ = -1; where_ = "in-process (fallback)";
    }
    return local_(frame);
}

SpBus::SpBus(const std::string& dev, std::function<std::string(const std::string&)> local)
    : bus_(dev, local), seq_(0) {}

std::string SpBus::txn(const std::string& body) {
    std::string req = busframe::build(++seq_, body);
    XfsLog("  [bus >>] %s\n", req.c_str());
    std::string resp = bus_.transceive(req);
    XfsLog("  [bus <<] %s\n", resp.c_str());
    long s; std::string rb;
    if (!busframe::parse(resp, s, rb)) return "NAK code=99 msg=frame";
    return rb;
}
