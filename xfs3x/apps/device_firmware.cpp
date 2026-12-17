// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * device_firmware.cpp — a firmware controller running as a SEPARATE PROCESS.
 * ---------------------------------------------------------------------------
 * This is the "silicon": it hosts each peripheral's firmware and serves the
 * framed device-bus protocol over a socket. Point an ATM at it with
 *     set LAB_FIRMWARE=127.0.0.1:9600
 * and the Service Providers talk to THIS process instead of an in-process copy
 * — the faithful "SP (in the XFS stack) <-> firmware (on the device)" topology.
 *
 * Usage: device_firmware [port]   (default 9600)
 */
#include "busnet.h"
#include "cdm_firmware.h"
#include "idc_firmware.h"
#include "pin_firmware.h"
#include "ptr_firmware.h"
#include "extras_firmware.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <mutex>

static std::mutex g_bus;   /* one controller board: serialize device I/O */

static std::string route(const std::string& dev, const std::string& frame) {
    std::lock_guard<std::mutex> lk(g_bus);
    if (dev == "CDM") return cdmFirmware().transceive(frame);
    if (dev == "IDC") return idcFirmware().transceive(frame);
    if (dev == "PIN") return pinFirmware().transceive(frame);
    if (dev == "PTR") return ptrFirmware().transceive(frame);
    if (dev == "CIM") return cimFirmware().transceive(frame);
    if (dev == "DEP") return depFirmware().transceive(frame);
    if (dev == "CAM") return camFirmware().transceive(frame);
    return "0 NAK code=98 msg=no_such_device *0000";
}

static void serve(int c) {
    std::string hello;
    if (!busnet::recvLine(c, hello)) { busnet::closeFd(c); return; }
    std::string dev = hello.compare(0, 6, "HELLO ") == 0 ? hello.substr(6) : "";
    busnet::sendLine(c, "OK");
    std::printf("[FW] %s connected\n", dev.c_str()); std::fflush(stdout);
    std::string frame;
    while (busnet::recvLine(c, frame))
        if (!busnet::sendLine(c, route(dev, frame))) break;
    std::printf("[FW] %s disconnected\n", dev.c_str()); std::fflush(stdout);
    busnet::closeFd(c);
}

int main(int argc, char** argv) {
    int port = argc > 1 ? std::atoi(argv[1]) : 9600;
    int lfd = busnet::listenOn(port);
    if (lfd < 0) { std::fprintf(stderr, "[FW] cannot listen on %d\n", port); return 1; }
    std::printf("========  device firmware controller on 127.0.0.1:%d  ========\n", port);
    std::printf("  hosting firmware: CDM, IDC, PIN, PTR, CIM, DEP, CAM\n");
    std::printf("  point the ATM at it:  set LAB_FIRMWARE=127.0.0.1:%d\n", port);
    std::fflush(stdout);
    while (true) {
        int c = busnet::acceptOne(lfd);
        if (c < 0) continue;
        std::thread(serve, c).detach();
    }
    return 0;
}
