// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * keyceremony_demo.cpp — TR-31 key blocks, remote key loading (RKL), and a
 * TLS-like secure channel, all in one walk-through.
 *
 *   A. Ceremony: a KBPK is shared between host and terminal.
 *   B. RKL: the host wraps a fresh Terminal PIN Key into a TR-31 block and
 *      "loads" it; the terminal unwraps and installs it.
 *   C. Tamper + wrong-KBPK tests: unwrap fails closed.
 *   D. Secure channel: host and issuer establish a session key and exchange an
 *      AES-encrypted, MAC'd message over a real socket.
 */
#include "tr31.h"
#include "securechan.h"
#include "net.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

static void showKey(const char* label, const uint8_t* b, int n) {
    std::printf("%s ", label);
    for (int i = 0; i < n; ++i) std::printf("%02X", b[i]);
    std::printf("\n");
}

/* the issuer side of the secure channel (runs on its own thread) */
static void secureServer(int port) {
    int lfd = tcp_listen(port);
    if (lfd < 0) return;
    int c = tcp_accept(lfd);
    uint8_t sk[16];
    if (securechan::handshakeServer(c, sk)) {
        std::string msg;
        if (securechan::recvSecure(c, sk, msg))
            std::printf("  [ISSUER] decrypted request: \"%s\"\n", msg.c_str());
        securechan::sendSecure(c, sk, "0210 APPROVED code=00");
    }
    tcp_close(c);
    tcp_close(lfd);
}

int main(void) {
    std::printf("==========  key ceremony + RKL + secure channel  ==========\n");

    /* A. ceremony: a Key Block Protection Key shared out-of-band */
    uint8_t kbpk[16] = {0x4B,0x42,0x50,0x4B,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xAA,0xBB,0xCC};
    std::printf("\n[A] ceremony: KBPK established between host and terminal (never sent in clear)\n");

    /* B. RKL: host wraps a fresh TPK into a TR-31 key block */
    uint8_t tpk[16] = {0x54,0x50,0x4B,0xF3,0x0F,0x1E,0x2D,0x3C,0x4B,0x5A,0x69,0x78,0x87,0x96,0xA5,0xB4};
    showKey("[B] fresh TPK to load       :", tpk, 16);
    std::string block = tr31::wrap(kbpk, tpk, 16, "P0", 'A', 'E', 1);  /* P0=PIN key, A=AES, E=encrypt */
    std::printf("    wrapped TR-31 block       : %s\n", tr31::header(block).c_str());
    std::printf("    block (%zu chars)          : %s...\n", block.size(), block.substr(0, 40).c_str());

    /* terminal unwraps + installs */
    uint8_t got[32]; int gotLen = 0;
    bool ok = tr31::unwrap(kbpk, block, got, gotLen);
    bool match = ok && gotLen == 16 && std::memcmp(got, tpk, 16) == 0;
    showKey("    terminal recovered TPK   :", got, gotLen);
    std::printf("    RKL result                : %s\n", match ? "LOADED (matches original)" : "FAILED");

    /* C. tamper + wrong-key */
    std::printf("\n[C] integrity tests:\n");
    std::string tampered = block; tampered[20] = (tampered[20] == 'A' ? 'B' : 'A');
    std::printf("    flip one ciphertext char  -> unwrap %s\n",
                tr31::unwrap(kbpk, tampered, got, gotLen) ? "OK (!!)" : "REJECTED");
    uint8_t wrong[16]; std::memcpy(wrong, kbpk, 16); wrong[0] ^= 0xFF;
    std::printf("    wrong KBPK                -> unwrap %s\n",
                tr31::unwrap(wrong, block, got, gotLen) ? "OK (!!)" : "REJECTED");

    /* D. TLS-like secure channel over a real socket */
    std::printf("\n[D] secure channel (models TLS on the switch<->issuer link):\n");
    const int PORT = 9555;
    std::thread srv(secureServer, PORT);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    int fd = tcp_connect("127.0.0.1", PORT);
    if (fd >= 0) {
        uint8_t sk[16];
        if (securechan::handshakeClient(fd, sk)) {
            std::printf("  [SWITCH] handshake done, session key established\n");
            securechan::sendSecure(fd, sk, "0200 auth $80 (encrypted on the wire)");
            std::string reply;
            if (securechan::recvSecure(fd, sk, reply))
                std::printf("  [SWITCH] decrypted response: \"%s\"\n", reply.c_str());
        }
        tcp_close(fd);
    }
    srv.join();

    std::printf("\n==========  done  ==========\n");
    return 0;
}
