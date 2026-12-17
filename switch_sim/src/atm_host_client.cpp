// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * atm_host_client.cpp — stands in for the ATM's conversation with the switch.
 * ---------------------------------------------------------------------------
 * Sends one withdrawal authorization request to the switch (lab terminal
 * protocol) and prints the response. This is the logic that will live inside the
 * real ATM app between "PIN captured" and "dispense": the terminal asks the host
 * "may I give this customer $X?" and only dispenses on APPROVED.
 *
 * Usage: atm_host_client [amount_cents] [pan] [terminal_id]
 *   e.g. atm_host_client 8000 4000000000000000 ATM00001
 */
#include "net.h"
#include "hsm.h"
#include "emv.h"
#include <cstdio>
#include <cstdlib>
#include <string>

/* pull a field out of a "RESULT=..;CODE=..;RRN=.." response line */
static std::string field(const std::string& s, const std::string& key) {
    size_t p = s.find(key + "=");
    if (p == std::string::npos) return "";
    p += key.size() + 1;
    size_t e = s.find(';', p);
    return s.substr(p, e == std::string::npos ? std::string::npos : e - p);
}

/* send one terminal request to the switch and print the response */
static int sendAndPrint(const std::string& req) {
    int fd = tcp_connect("127.0.0.1", 9000);
    if (fd < 0) { std::fprintf(stderr, "[ATM] cannot reach switch\n"); return 1; }
    std::printf("[ATM] -> %s\n", req.c_str());
    send_framed(fd, req);
    std::string resp;
    if (recv_framed(fd, resp)) std::printf("[ATM] <- switch: %s\n", resp.c_str());
    tcp_close(fd);
    return 0;
}

int main(int argc, char** argv) {
    /* admin ops: atm_host_client settlement | echo */
    if (argc > 1 && (std::string(argv[1]) == "settlement" || std::string(argv[1]) == "echo")) {
        std::string op = (std::string(argv[1]) == "settlement") ? "SETTLEMENT" : "ECHO";
        int fd = tcp_connect("127.0.0.1", 9000);
        if (fd < 0) { std::fprintf(stderr, "[ATM] cannot reach switch\n"); return 1; }
        std::string req = "OP=" + op + ";TERMINAL=ATM00001";
        std::printf("[ATM] -> switch: %s\n", op.c_str());
        send_framed(fd, req);
        std::string resp;
        if (recv_framed(fd, resp)) std::printf("[ATM] <- switch: %s\n", resp.c_str());
        tcp_close(fd);
        return 0;
    }

    /* other transaction types: balance | deposit | transfer | pinchange */
    std::string op0 = (argc > 1) ? argv[1] : "";
    if (op0 == "balance" && argc >= 4) {
        std::string pan = argv[2], pb = hsm::encryptPinBlock(argv[3], pan, "TPK");
        return sendAndPrint("OP=BALANCE;PAN=" + pan + ";PINBLOCK=" + pb + ";TERMINAL=ATM01");
    }
    if (op0 == "deposit" && argc >= 4) {
        std::string pan = argv[3], pb = hsm::encryptPinBlock(argc >= 5 ? argv[4] : "1234", pan, "TPK");
        return sendAndPrint("OP=DEPOSIT;PAN=" + pan + ";AMOUNT=" + argv[2] + ";PINBLOCK=" + pb + ";TERMINAL=ATM01");
    }
    if (op0 == "transfer" && argc >= 5) {
        std::string from = argv[3], to = argv[4];
        std::string pb = hsm::encryptPinBlock(argc >= 6 ? argv[5] : "1234", from, "TPK");
        return sendAndPrint("OP=TRANSFER;PAN=" + from + ";TOPAN=" + to + ";AMOUNT=" + argv[2] +
                            ";PINBLOCK=" + pb + ";TERMINAL=ATM01");
    }
    if (op0 == "issue" && argc >= 5) {
        std::string pan = argv[2], pb = hsm::encryptPinBlock(argv[4], pan, "TPK");
        return sendAndPrint("OP=ISSUE;PAN=" + pan + ";AMOUNT=" + argv[3] + ";PINBLOCK=" + pb +
                            ";TERMINAL=ADMIN");
    }
    if (op0 == "pinchange" && argc >= 5) {
        std::string pan = argv[2];
        std::string oldB = hsm::encryptPinBlock(argv[3], pan, "TPK");
        std::string newB = hsm::encryptPinBlock(argv[4], pan, "TPK");
        return sendAndPrint("OP=PINCHANGE;PAN=" + pan + ";PINBLOCK=" + oldB + ";NEWPINBLOCK=" + newB +
                            ";TERMINAL=ATM01");
    }

    /* cardless: stage on a phone, redeem at the ATM with the OTP (no card) */
    if (op0 == "stage" && argc >= 4) {
        std::string pan = argv[3];
        std::string pb = hsm::encryptPinBlock(argc >= 5 ? argv[4] : "1234", pan, "TPK");
        return sendAndPrint("OP=STAGE;PAN=" + pan + ";AMOUNT=" + argv[2] + ";PINBLOCK=" + pb + ";TERMINAL=MOBILE-APP");
    }
    if (op0 == "cardless" && argc >= 3) {
        return sendAndPrint("OP=CARDLESS;CODE=" + std::string(argv[2]) + ";TERMINAL=ATM01");
    }

    /* emv <cents> [pan] [pin] : an online chip withdrawal (ARQC -> issuer -> ARPC) */
    if (op0 == "emv" && argc >= 3) {
        long cents = std::strtol(argv[2], 0, 10);
        std::string pan = (argc > 3) ? argv[3] : "4000000000000000";
        std::string pin = (argc > 4) ? argv[4] : "1234";
        unsigned un = 0x1A2B3C4D;
        EmvCard card(pan); card.selectApplication();
        /* offline data authentication (SDA) BEFORE going online */
        std::string sda = emv::signStaticData(pan);
        std::printf("[ATM] offline SDA: card static data %s\n",
                    emv::verifyStaticData(pan, sda) ? "VERIFIED (card data authentic)" : "FAILED (reject card)");
        unsigned short atc = 0; std::string arqc;
        card.generateAC(emv::buildCdol1(cents, un), atc, arqc);
        std::string pb = hsm::encryptPinBlock(pin, pan, "TPK");
        char req[512];
        std::snprintf(req, sizeof(req),
            "OP=WITHDRAWAL;PAN=%s;AMOUNT=%ld;CURRENCY=840;PINBLOCK=%s;ARQC=%s;ATC=%u;UN=%u;TERMINAL=ATM-EMV",
            pan.c_str(), cents, pb.c_str(), arqc.c_str(), (unsigned)atc, un);
        int fd = tcp_connect("127.0.0.1", 9000);
        if (fd < 0) { std::fprintf(stderr, "[ATM] cannot reach switch\n"); return 1; }
        std::printf("[ATM] chip read: ATC=%u ARQC=%s\n[ATM] -> %s\n", (unsigned)atc, arqc.c_str(), req);
        send_framed(fd, req);
        std::string resp;
        if (recv_framed(fd, resp)) {
            std::printf("[ATM] <- switch: %s\n", resp.c_str());
            std::string arpc = field(resp, "ARPC");
            if (!arpc.empty()) {
                bool ok = emv::verifyArpc(pan, atc, arqc, arpc, "3030");
                std::printf("[ATM] ARPC=%s -> issuer %s\n", arpc.c_str(),
                            ok ? "AUTHENTICATED (issuer genuine) -> TC/approved" : "NOT authenticated -> reject");
                std::string script = field(resp, "script");
                if (!script.empty()) std::printf("[ATM] card executed issuer script %s\n", script.c_str());
            }
        }
        tcp_close(fd);
        return 0;
    }

    long amount   = (argc > 1) ? std::strtol(argv[1], 0, 10) : 8000;   /* cents */
    std::string pan = (argc > 2) ? argv[2] : "4000000000000000";
    std::string tid = (argc > 3) ? argv[3] : "ATM00001";
    std::string pin = (argc > 4) ? argv[4] : "1234";                   /* entered on the EPP */

    /* a plausible fake track 2 built from the PAN */
    std::string track2 = ";" + pan + "=30091010000000000000?";
    /* The EPP builds an ISO-9564 block and encrypts it under the Terminal PIN
     * Key. Only this ciphertext leaves the terminal. */
    std::string pinblock = hsm::encryptPinBlock(pin, pan, "TPK");

    char req[512];
    std::snprintf(req, sizeof(req),
        "OP=WITHDRAWAL;PAN=%s;TRACK2=%s;AMOUNT=%ld;CURRENCY=840;PINBLOCK=%s;TERMINAL=%s",
        pan.c_str(), track2.c_str(), amount, pinblock.c_str(), tid.c_str());

    int fd = tcp_connect("127.0.0.1", 9000);
    if (fd < 0) { std::fprintf(stderr, "[ATM] cannot reach switch on 9000\n"); return 1; }

    std::printf("[ATM] -> switch: request $%ld.%02ld on card ...%s\n",
                amount / 100, amount % 100, pan.substr(pan.size() - 4).c_str());
    send_framed(fd, req);

    std::string resp;
    if (recv_framed(fd, resp)) std::printf("[ATM] <- switch: %s\n", resp.c_str());
    else                       std::printf("[ATM] no response from switch\n");
    tcp_close(fd);

    /* After a successful dispense, confirm with a completion advice so the issuer
     * resolves its in-doubt journal entry. Pass "nocomplete" to simulate an ATM
     * crash after auth (leaves the txn in-doubt -> auto-reversed on issuer restart). */
    bool nocomplete = false;
    for (int i = 1; i < argc; ++i) if (std::string(argv[i]) == "nocomplete") nocomplete = true;

    if (field(resp, "RESULT") == "APPROVED") {
        std::string rrn = field(resp, "RRN");
        if (nocomplete) {
            std::printf("[ATM] (nocomplete) simulating crash after auth — NO completion advice\n");
        } else {
            int fd2 = tcp_connect("127.0.0.1", 9000);
            if (fd2 >= 0) {
                char c[256];
                std::snprintf(c, sizeof(c), "OP=COMPLETION;PAN=%s;AMOUNT=%ld;ORIGRRN=%s;TERMINAL=%s",
                              pan.c_str(), amount, rrn.c_str(), tid.c_str());
                send_framed(fd2, c);
                std::string cr;
                if (recv_framed(fd2, cr)) std::printf("[ATM] -> completion: %s\n", cr.c_str());
                tcp_close(fd2);
            }
        }
    }
    return 0;
}
