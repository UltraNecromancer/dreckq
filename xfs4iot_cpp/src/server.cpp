// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * server.cpp — native C++ XFS4IoT server (ServicePublisher + CashDispenser).
 * The WebSocket/JSON generation, ported off Python. Run: ./xfs4iot_server
 *   ws://127.0.0.1:8082/xfs4iot/v1.0/ServicePublisher   (discovery)
 *   ws://127.0.0.1:8082/xfs4iot/v1.0/CashDispenser       (dispense)
 */
#include "ws.h"
#include "xfs4iot.h"
#include "net.h"
#include <cstdio>
#include <string>
#include <vector>
#include <utility>

static const int PORT = 8082;

/* virtual cassettes: (denomination, count), largest first */
static std::vector<std::pair<int, long> > g_cass = { {100,200}, {50,300}, {20,500}, {10,500} };

static std::string cashUnitsJson() {
    std::string j = "{\"cashUnits\":[";
    for (size_t i = 0; i < g_cass.size(); ++i) {
        if (i) j += ",";
        j += "{\"unit\":\"USD" + std::to_string(g_cass[i].first) + "\",\"currency\":\"USD\",\"value\":" +
             std::to_string(g_cass[i].first) + ",\"count\":" + std::to_string(g_cass[i].second) + "}";
    }
    return j + "]}";
}

/* greedy note mix; returns false if the amount can't be made exactly */
static bool planMix(long amount, std::vector<std::pair<int,long> >& plan) {
    long rem = amount;
    for (size_t i = 0; i < g_cass.size(); ++i) {
        int d = g_cass[i].first; if (d > rem || g_cass[i].second == 0) continue;
        long take = rem / d; if (take > g_cass[i].second) take = g_cass[i].second;
        if (take) { plan.push_back(std::make_pair(d, take)); rem -= take * d; }
    }
    return rem == 0;
}

static void publisherLoop(int fd) {
    std::printf("[server] client on ServicePublisher\n");
    std::string m;
    while (ws::recvText(fd, m)) {
        if (x4::type(m) != "command") continue;
        std::string name = x4::name(m); long rid = x4::requestId(m);
        ws::sendText(fd, x4::acknowledge(name, rid), false);
        std::string payload = "{\"services\":[{\"serviceUri\":\"ws://127.0.0.1:8082/xfs4iot/v1.0/CashDispenser\","
                              "\"interface\":\"CashDispenser\"}]}";
        ws::sendText(fd, x4::completion(name, rid, "success", payload), false);
    }
}

static void dispenserLoop(int fd) {
    std::printf("[server] client on CashDispenser\n");
    std::string m;
    while (ws::recvText(fd, m)) {
        if (x4::type(m) != "command") continue;
        std::string name = x4::name(m); long rid = x4::requestId(m);
        ws::sendText(fd, x4::acknowledge(name, rid), false);

        if (name == "CashManagement.GetCashUnitInfo") {
            ws::sendText(fd, x4::completion(name, rid, "success", cashUnitsJson()), false);
        } else if (name == "CashDispenser.Dispense") {
            long amount = x4::jNum(m, "amount");
            std::vector<std::pair<int,long> > plan;
            if (amount <= 0 || amount % 10 != 0) {
                ws::sendText(fd, x4::completion(name, rid, "invalidData", "{}"), false);
            } else if (!planMix(amount, plan)) {
                ws::sendText(fd, x4::completion(name, rid, "userError", "{}"), false);
            } else {
                std::string bd = "{";
                for (size_t i = 0; i < plan.size(); ++i) {
                    for (size_t c = 0; c < g_cass.size(); ++c)
                        if (g_cass[c].first == plan[i].first) { g_cass[c].second -= plan[i].second; break; }
                    ws::sendText(fd, x4::event(name + ".NotesDispensed", rid,
                        "{\"denomination\":" + std::to_string(plan[i].first) +
                        ",\"count\":" + std::to_string(plan[i].second) + "}"), false);
                    std::printf("  [DISPENSER] released %ld x USD%d (simulated)\n", plan[i].second, plan[i].first);
                    if (i) bd += ",";
                    bd += "\"" + std::to_string(plan[i].first) + "\":" + std::to_string(plan[i].second);
                }
                bd += "}";
                ws::sendText(fd, x4::completion(name, rid, "success",
                    "{\"amount\":" + std::to_string(amount) + ",\"breakdown\":" + bd +
                    ",\"status\":\"readyToPresent\"}"), false);
            }
        } else if (name == "CashDispenser.Present") {
            std::printf("  [DISPENSER] shutter opened, cash presented (simulated)\n");
            ws::sendText(fd, x4::completion(name, rid, "success", "{\"presented\":true}"), false);
        } else {
            ws::sendText(fd, x4::completion(name, rid, "unsupportedCommand", "{}"), false);
        }
    }
}

int main(void) {
    int lfd = tcp_listen(PORT);
    if (lfd < 0) { std::fprintf(stderr, "[server] cannot listen on %d\n", PORT); return 1; }
    std::printf("[server] XFS4IoT (C++) up on ws://127.0.0.1:%d\n", PORT);
    std::fflush(stdout);
    for (;;) {
        int c = tcp_accept(lfd);
        if (c < 0) continue;
        std::string path = ws::acceptHandshake(c);
        if (path.find("ServicePublisher") != std::string::npos) publisherLoop(c);
        else if (path.find("CashDispenser") != std::string::npos) dispenserLoop(c);
        tcp_close(c);
    }
    return 0;
}
