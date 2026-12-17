// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/* securechan.cpp — TLS-like record layer over our AES (see securechan.h). */
#include "securechan.h"
#include "net.h"
#include "aes.h"
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace {

/* lab "link master key" both endpoints are provisioned with (a ZMK, morally). */
const uint8_t LINK_KEY[16] = {0x4C,0x4E,0x4B,0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xAA,0xBB,0xCC};

void seedOnce() { static bool s = false; if (!s) { std::srand((unsigned)std::time(0) ^ 0x5c); s = true; } }

std::string randBytes(int n) {
    seedOnce();
    std::string s; s.resize(n);
    for (int i = 0; i < n; ++i) s[i] = (char)(std::rand() & 0xFF);
    return s;
}

void deriveSK(const std::string& cn, const std::string& sn, uint8_t sk[16]) {
    uint8_t in[16];
    for (int i = 0; i < 16; ++i) in[i] = (uint8_t)cn[i] ^ (uint8_t)sn[i];   /* mix both nonces */
    aes128_encrypt_block(LINK_KEY, in, sk);
}

std::vector<uint8_t> cbcEnc(const uint8_t k[16], const uint8_t iv[16], const std::vector<uint8_t>& pt) {
    std::vector<uint8_t> ct(pt.size()); uint8_t prev[16]; std::memcpy(prev, iv, 16);
    for (size_t o = 0; o < pt.size(); o += 16) {
        uint8_t b[16], e[16]; for (int i = 0; i < 16; ++i) b[i] = pt[o+i] ^ prev[i];
        aes128_encrypt_block(k, b, e); std::memcpy(&ct[o], e, 16); std::memcpy(prev, e, 16);
    }
    return ct;
}
std::vector<uint8_t> cbcDec(const uint8_t k[16], const uint8_t iv[16], const std::vector<uint8_t>& ct) {
    std::vector<uint8_t> pt(ct.size()); uint8_t prev[16]; std::memcpy(prev, iv, 16);
    for (size_t o = 0; o < ct.size(); o += 16) {
        uint8_t d[16]; aes128_decrypt_block(k, &ct[o], d);
        for (int i = 0; i < 16; ++i) pt[o+i] = d[i] ^ prev[i]; std::memcpy(prev, &ct[o], 16);
    }
    return pt;
}
std::string mac8(const uint8_t k[16], const std::vector<uint8_t>& data) {
    std::vector<uint8_t> m = data; while (m.size() % 16) m.push_back(0);
    uint8_t prev[16]; std::memset(prev, 0, 16);
    for (size_t o = 0; o < m.size(); o += 16) {
        uint8_t b[16], e[16]; for (int i = 0; i < 16; ++i) b[i] = m[o+i] ^ prev[i];
        aes128_encrypt_block(k, b, e); std::memcpy(prev, e, 16);
    }
    return std::string((char*)prev, 8);
}

} /* anonymous namespace */

namespace securechan {

bool handshakeClient(int fd, uint8_t sk[16]) {
    std::string cn = randBytes(16);
    if (!send_framed(fd, cn)) return false;
    std::string sn; if (!recv_framed(fd, sn) || sn.size() != 16) return false;
    deriveSK(cn, sn, sk);
    return true;
}
bool handshakeServer(int fd, uint8_t sk[16]) {
    std::string cn; if (!recv_framed(fd, cn) || cn.size() != 16) return false;
    std::string sn = randBytes(16);
    if (!send_framed(fd, sn)) return false;
    deriveSK(cn, sn, sk);
    return true;
}

bool sendSecure(int fd, const uint8_t sk[16], const std::string& plaintext) {
    std::vector<uint8_t> pt;                                 /* [len(2 BE)] + data, zero-padded */
    pt.push_back((uint8_t)(plaintext.size() >> 8)); pt.push_back((uint8_t)(plaintext.size() & 0xFF));
    pt.insert(pt.end(), plaintext.begin(), plaintext.end());
    while (pt.size() % 16) pt.push_back(0);
    std::string ivs = randBytes(16);
    uint8_t iv[16]; std::memcpy(iv, ivs.data(), 16);
    std::vector<uint8_t> ct = cbcEnc(sk, iv, pt);
    std::vector<uint8_t> macIn(iv, iv + 16); macIn.insert(macIn.end(), ct.begin(), ct.end());
    std::string rec(ivs);                                    /* iv */
    rec.append((char*)(ct.empty() ? 0 : &ct[0]), ct.size()); /* ciphertext */
    rec += mac8(sk, macIn);                                  /* 8-byte MAC */
    return send_framed(fd, rec);
}

bool recvSecure(int fd, const uint8_t sk[16], std::string& plaintext) {
    std::string rec; if (!recv_framed(fd, rec)) return false;
    if (rec.size() < 16 + 16 + 8 || (rec.size() - 24) % 16 != 0) return false;
    uint8_t iv[16]; std::memcpy(iv, rec.data(), 16);
    std::string mac = rec.substr(rec.size() - 8);
    std::vector<uint8_t> ct(rec.begin() + 16, rec.end() - 8);
    std::vector<uint8_t> macIn(iv, iv + 16); macIn.insert(macIn.end(), ct.begin(), ct.end());
    if (mac8(sk, macIn) != mac) return false;                /* tamper / wrong key -> fail closed */
    std::vector<uint8_t> pt = cbcDec(sk, iv, ct);
    if (pt.size() < 2) return false;
    size_t len = ((size_t)pt[0] << 8) | pt[1];
    if (2 + len > pt.size()) return false;
    plaintext.assign((char*)&pt[2], len);
    return true;
}

} /* namespace securechan */
