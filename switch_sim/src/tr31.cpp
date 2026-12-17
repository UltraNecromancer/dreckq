// free signals: https://194-242-56-10.sslip.io/m/gh
/* tr31.cpp — TR-31 key block over real AES-128 (see tr31.h). */
#include "tr31.h"
#include "aes.h"
#include <cstring>
#include <cstdio>
#include <vector>

namespace {

std::string toHex(const uint8_t* b, size_t n) {
    static const char* H = "0123456789ABCDEF";
    std::string s; for (size_t i = 0; i < n; ++i) { s += H[b[i] >> 4]; s += H[b[i] & 0xF]; } return s;
}
int nib(char c) { if (c>='0'&&c<='9')return c-'0'; if (c>='A'&&c<='F')return c-'A'+10; if (c>='a'&&c<='f')return c-'a'+10; return 0; }
std::vector<uint8_t> fromHex(const std::string& h) {
    std::vector<uint8_t> v; for (size_t i = 0; i + 1 < h.size(); i += 2) v.push_back((uint8_t)((nib(h[i])<<4)|nib(h[i+1]))); return v;
}

/* derive the block encryption + auth keys from the KBPK (simplified). */
void deriveKB(const uint8_t kbpk[16], uint8_t kbek[16], uint8_t kbak[16]) {
    uint8_t c1[16]; std::memset(c1, 0, 16); c1[0] = 0x01;   /* encryption-key constant */
    uint8_t c2[16]; std::memset(c2, 0, 16); c2[0] = 0x02;   /* auth-key constant       */
    aes128_encrypt_block(kbpk, c1, kbek);
    aes128_encrypt_block(kbpk, c2, kbak);
}

std::vector<uint8_t> cbcEncrypt(const uint8_t key[16], const std::vector<uint8_t>& pt) {
    std::vector<uint8_t> ct(pt.size());
    uint8_t prev[16]; std::memset(prev, 0, 16);            /* IV = 0 */
    for (size_t off = 0; off < pt.size(); off += 16) {
        uint8_t blk[16], enc[16];
        for (int i = 0; i < 16; ++i) blk[i] = pt[off + i] ^ prev[i];
        aes128_encrypt_block(key, blk, enc);
        std::memcpy(&ct[off], enc, 16); std::memcpy(prev, enc, 16);
    }
    return ct;
}
std::vector<uint8_t> cbcDecrypt(const uint8_t key[16], const std::vector<uint8_t>& ct) {
    std::vector<uint8_t> pt(ct.size());
    uint8_t prev[16]; std::memset(prev, 0, 16);
    for (size_t off = 0; off < ct.size(); off += 16) {
        uint8_t dec[16];
        aes128_decrypt_block(key, &ct[off], dec);
        for (int i = 0; i < 16; ++i) pt[off + i] = dec[i] ^ prev[i];
        std::memcpy(prev, &ct[off], 16);
    }
    return pt;
}
std::string cbcMac8(const uint8_t key[16], const std::vector<uint8_t>& data) {
    std::vector<uint8_t> m = data; while (m.size() % 16) m.push_back(0);
    uint8_t prev[16]; std::memset(prev, 0, 16);
    for (size_t off = 0; off < m.size(); off += 16) {
        uint8_t blk[16], enc[16];
        for (int i = 0; i < 16; ++i) blk[i] = m[off + i] ^ prev[i];
        aes128_encrypt_block(key, blk, enc); std::memcpy(prev, enc, 16);
    }
    return toHex(prev, 8);
}

} /* anonymous namespace */

namespace tr31 {

std::string wrap(const uint8_t kbpk[16], const uint8_t* key, int keyLen,
                 const std::string& usage, char algo, char mode, int kvn) {
    uint8_t kbek[16], kbak[16]; deriveKB(kbpk, kbek, kbak);

    /* key data = [reserved][key length in bytes] + key + zero pad to 16 */
    std::vector<uint8_t> kd; kd.push_back(0x00); kd.push_back((uint8_t)keyLen);
    for (int i = 0; i < keyLen; ++i) kd.push_back(key[i]);
    while (kd.size() % 16) kd.push_back(0x00);
    std::vector<uint8_t> ct = cbcEncrypt(kbek, kd);
    std::string ctHex = toHex(&ct[0], ct.size());

    int blockLen = 16 + (int)ctHex.size() + 16;            /* header + ct hex + mac hex */
    char hdr[24];
    std::snprintf(hdr, sizeof(hdr), "D%04d%s%c%c%02dN0000", blockLen, usage.c_str(), algo, mode, kvn % 100);
    std::string header(hdr, 16);

    std::vector<uint8_t> macIn(header.begin(), header.end());
    macIn.insert(macIn.end(), ct.begin(), ct.end());
    return header + ctHex + cbcMac8(kbak, macIn);
}

bool unwrap(const uint8_t kbpk[16], const std::string& block, uint8_t* keyOut, int& keyLenOut) {
    if (block.size() < 16 + 16) return false;
    std::string header = block.substr(0, 16);
    std::string body = block.substr(16);
    if (body.size() < 16) return false;
    std::string macHex = body.substr(body.size() - 16);
    std::string ctHex = body.substr(0, body.size() - 16);

    uint8_t kbek[16], kbak[16]; deriveKB(kbpk, kbek, kbak);
    std::vector<uint8_t> ct = fromHex(ctHex);
    std::vector<uint8_t> macIn(header.begin(), header.end());
    macIn.insert(macIn.end(), ct.begin(), ct.end());
    if (cbcMac8(kbak, macIn) != macHex) return false;      /* tamper / wrong KBPK */

    std::vector<uint8_t> kd = cbcDecrypt(kbek, ct);
    if (kd.size() < 2) return false;
    int keyLen = kd[1];
    if (keyLen <= 0 || keyLen > 32 || (size_t)(2 + keyLen) > kd.size()) return false;
    for (int i = 0; i < keyLen; ++i) keyOut[i] = kd[2 + i];
    keyLenOut = keyLen;
    return true;
}

std::string header(const std::string& block) {
    if (block.size() < 16) return "";
    std::string h = block.substr(0, 16);
    return "version=" + h.substr(0,1) + " len=" + h.substr(1,4) + " usage=" + h.substr(5,2) +
           " algo=" + h.substr(7,1) + " mode=" + h.substr(8,1) + " kvn=" + h.substr(9,2);
}

} /* namespace tr31 */
