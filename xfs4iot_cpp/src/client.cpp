/*
 * client.cpp — native C++ XFS4IoT client. Discovers the dispenser, then runs a
 * withdrawal, printing the Command -> Acknowledge -> Event -> Completion flow.
 * Run the server first.  Usage: ./xfs4iot_client [amount]
 */
#include "ws.h"
#include "xfs4iot.h"
#include "net.h"
#include <cstdio>
#include <cstdlib>
#include <string>

static const char* HOST = "127.0.0.1";
static const int   PORT = 8082;
static long g_rid = 0;

/* send a command, then drain messages until this request's completion */
static std::string runCommand(int fd, const std::string& name, const std::string& payload = "{}") {
    long rid = ++g_rid;
    ws::sendText(fd, x4::command(name, rid, payload), true);   /* client frames are masked */
    std::printf("\n--> COMMAND     %s  req=%ld  %s\n", name.c_str(), rid, payload.c_str());
    std::string m;
    while (ws::recvText(fd, m)) {
        if (x4::requestId(m) != rid) continue;
        std::string t = x4::type(m);
        if (t == "acknowledge") std::printf("<-- ACK         %s  req=%ld\n", name.c_str(), rid);
        else if (t == "event")  std::printf("<-- EVENT       %s  %s\n", x4::name(m).c_str(),
                                             m.substr(m.find("\"payload\"")).c_str());
        else if (t == "completion") {
            std::printf("<-- COMPLETION  %s  code=%s  %s\n", name.c_str(),
                        x4::completionCode(m).c_str(), m.substr(m.find("\"payload\"")).c_str());
            return m;
        }
    }
    return "";
}

static int wsConnect(const std::string& path) {
    int fd = tcp_connect(HOST, PORT);
    if (fd < 0) { std::fprintf(stderr, "[client] cannot reach server\n"); return -1; }
    if (!ws::connectHandshake(fd, HOST, path)) { std::fprintf(stderr, "[client] WS handshake failed\n"); tcp_close(fd); return -1; }
    return fd;
}

int main(int argc, char** argv) {
    long amount = (argc > 1) ? std::atol(argv[1]) : 80;

    /* 1) discovery via the ServicePublisher */
    int pub = wsConnect("/xfs4iot/v1.0/ServicePublisher");
    if (pub < 0) return 1;
    std::string disc = runCommand(pub, "ServicePublisher.GetServices");
    std::string uri = x4::jStr(disc, "serviceUri");
    tcp_close(pub);
    size_t sp = uri.find("/xfs4iot");
    std::string dispPath = (sp != std::string::npos) ? uri.substr(sp) : "/xfs4iot/v1.0/CashDispenser";
    std::printf("\n[client] discovered CashDispenser at %s\n", dispPath.c_str());

    /* 2) drive the dispenser */
    int fd = wsConnect(dispPath);
    if (fd < 0) return 1;
    runCommand(fd, "CashManagement.GetCashUnitInfo");
    std::string done = runCommand(fd, "CashDispenser.Dispense",
                                  "{\"amount\":" + std::to_string(amount) + ",\"currency\":\"USD\"}");
    if (x4::completionCode(done) == "success") {
        runCommand(fd, "CashDispenser.Present");
        std::printf("\n[client] transaction complete: dispensed and presented $%ld\n", amount);
    } else {
        std::printf("\n[client] dispense refused: %s\n", x4::completionCode(done).c_str());
    }
    tcp_close(fd);
    return 0;
}
