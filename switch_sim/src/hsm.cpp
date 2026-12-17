// free signals: https://194-242-56-10.sslip.io/m/gh
/* hsm.cpp — HSM model over real AES-128 (see hsm.h). */
#include "hsm.h"
#include "aes.h"
#include <cstring>
#include <cstdint>

namespace {

/* --- clearly-labeled NON-SECRET lab keys (never use anywhere real) -------- */
const uint8_t K_TPK[16] = {0x54,0x50,0x4B,0x01,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xAA,0xBB,0xCC};
const uint8_t K_ZPK[16] = {0x5A,0x50,0x4B,0x02,0xDE,0xAD,0xBE,0xEF,0xCA,0xFE,0xBA,0xBE,0x01,0x23,0x45,0x67};
const uint8_t K_ZAK[16] = {0x5A,0x41,0x4B,0x03,0x0F,0x1E,0x2D,0x3C,0x4B,0x5A,0x69,0x78,0x87,0x96,0xA5,0xB4};
const uint8_t K_PVK[16] = {0x50,0x56,0x4B,0x04,0xFE,0xED,0xFA,0xCE,0x13,0x37,0xC0,0xDE,0xAB,0xCD,0xEF,0x00};

const uint8_t* resolveKey(const std::string& name) {
    if (name == "TPK") return K_TPK;
    if (name == "ZPK") return K_ZPK;
    if (name == "ZAK") return K_ZAK;
    if (name == "PVK") return K_PVK;
    return 0;
}

/* --- hex helpers --------------------------------------------------------- */
int nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}
std::string toHex(const uint8_t* b, int n) {
    static const char* H = "0123456789ABCDEF";
    std::string s; s.reserve(n * 2);
    for (int i = 0; i < n; ++i) { s += H[b[i] >> 4]; s += H[b[i] & 0xF]; }
    return s;
}
void fromHex(const std::string& h, uint8_t* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = (uint8_t)((nib(h[2*i]) << 4) | nib(h[2*i+1]));
}

/* --- ISO 9564 Format-0 helpers ------------------------------------------- */
void panField(const std::string& pan, uint8_t out8[8]) {
    std::string digits = pan.size() ? pan.substr(0, pan.size() - 1) : "";   /* drop check digit */
    std::string r12 = digits.size() >= 12 ? digits.substr(digits.size() - 12)
                                          : std::string(12 - digits.size(), '0') + digits;
    char f[17]; f[0]=f[1]=f[2]=f[3]='0';
    for (int i = 0; i < 12; ++i) f[4+i] = r12[i];
    for (int i = 0; i < 8; ++i) out8[i] = (uint8_t)((nib(f[2*i]) << 4) | nib(f[2*i+1]));
}
void iso0Clear(const std::string& pin, const std::string& pan, uint8_t out8[8]) {
    char p[17]; int L = (int)pin.size();
    p[0] = '0'; p[1] = "0123456789ABCDEF"[L];
    for (int i = 0; i < 14; ++i) p[2+i] = (i < L) ? pin[i] : 'F';
    uint8_t pinF[8], panF[8];
    for (int i = 0; i < 8; ++i) pinF[i] = (uint8_t)((nib(p[2*i]) << 4) | nib(p[2*i+1]));
    panField(pan, panF);
    for (int i = 0; i < 8; ++i) out8[i] = pinF[i] ^ panF[i];
}
/* recover the PIN from an ISO-0 clear block + PAN ("" if malformed). */
std::string iso0Extract(const uint8_t block8[8], const std::string& pan) {
    uint8_t panF[8]; panField(pan, panF);
    uint8_t pinF[8]; for (int i = 0; i < 8; ++i) pinF[i] = block8[i] ^ panF[i];
    int L = pinF[0] & 0x0F;
    if ((pinF[0] >> 4) != 0 || L < 4 || L > 12) return "";
    static const char* H = "0123456789ABCDEF";
    std::string pin;
    for (int d = 0; d < L; ++d) {
        int nibIndex = 2 + d;                       /* nibble 0=fmt,1=len,2.. */
        int byte = nibIndex / 2, hi = (nibIndex % 2) == 0;
        int v = hi ? (pinF[byte] >> 4) : (pinF[byte] & 0x0F);
        if (v > 9) return "";
        pin += H[v];
    }
    return pin;
}

/* Decimalize an AES output into 4 decimal digits (IBM/Visa-style). */
std::string decimalize4(const uint8_t* b, int n) {
    std::string hex = toHex(b, n), out;
    for (size_t i = 0; i < hex.size() && out.size() < 4; ++i)      /* pass 1: 0-9 */
        if (hex[i] >= '0' && hex[i] <= '9') out += hex[i];
    for (size_t i = 0; i < hex.size() && out.size() < 4; ++i)      /* pass 2: A-F -> 0-5 */
        if (hex[i] >= 'A' && hex[i] <= 'F') out += (char)('0' + (hex[i] - 'A'));
    while (out.size() < 4) out += '0';
    return out;
}

} /* anonymous namespace */

namespace hsm {

std::string kcv(const std::string& keyName) {
    const uint8_t* k = resolveKey(keyName);
    if (!k) return "";
    uint8_t zero[16] = {0}, out[16];
    aes128_encrypt_block(k, zero, out);
    return toHex(out, 3);   /* 6-hex KCV */
}

std::string encryptPinBlock(const std::string& pin, const std::string& pan, const std::string& keyName) {
    const uint8_t* k = resolveKey(keyName);
    if (!k) return "";
    uint8_t clear16[16] = {0}, out[16];
    iso0Clear(pin, pan, clear16);            /* ISO-0 core in bytes 0..7, 0-pad 8..15 */
    aes128_encrypt_block(k, clear16, out);
    return toHex(out, 16);                   /* 32 hex chars */
}

std::string translatePinBlock(const std::string& blockHex, const std::string& fromKey, const std::string& toKey) {
    const uint8_t* kf = resolveKey(fromKey); const uint8_t* kt = resolveKey(toKey);
    if (!kf || !kt || blockHex.size() != 32) return "";
    uint8_t cin[16], clear[16], out[16];
    fromHex(blockHex, cin, 16);
    aes128_decrypt_block(kf, cin, clear);    /* decrypt under source key ... */
    aes128_encrypt_block(kt, clear, out);    /* ... re-encrypt under dest key, in-HSM */
    std::memset(clear, 0, sizeof(clear));    /* wipe the clear block */
    return toHex(out, 16);
}

std::string computePvv(const std::string& pan, const std::string& pin) {
    const uint8_t* k = resolveKey("PVK");
    std::string digits = pan.size() ? pan.substr(0, pan.size() - 1) : "";
    std::string r11 = digits.size() >= 11 ? digits.substr(digits.size() - 11)
                                          : std::string(11 - digits.size(), '0') + digits;
    std::string tsp = r11 + "1" + pin;       /* 11 PAN + PVKI(1) + PIN */
    uint8_t in[16] = {0}, out[16];
    for (size_t i = 0; i < tsp.size() && i < 16; ++i) in[i] = (uint8_t)tsp[i];
    aes128_encrypt_block(k, in, out);
    return decimalize4(out, 16);
}

bool verifyPin(const std::string& blockHexUnderZpk, const std::string& pan, const std::string& storedPvv) {
    if (blockHexUnderZpk.size() != 32) return false;
    const uint8_t* k = resolveKey("ZPK");
    uint8_t cin[16], clear[16];
    fromHex(blockHexUnderZpk, cin, 16);
    aes128_decrypt_block(k, cin, clear);     /* recover clear block inside the HSM */
    std::string pin = iso0Extract(clear, pan);
    std::memset(clear, 0, sizeof(clear));
    if (pin.empty()) return false;
    bool ok = (computePvv(pan, pin) == storedPvv);
    /* pin goes out of scope here — never returned, never logged */
    return ok;
}

std::string computePvvFromBlock(const std::string& blockHexUnderZpk, const std::string& pan) {
    if (blockHexUnderZpk.size() != 32) return "";
    const uint8_t* k = resolveKey("ZPK");
    uint8_t cin[16], clear[16];
    fromHex(blockHexUnderZpk, cin, 16);
    aes128_decrypt_block(k, cin, clear);         /* recover clear block in-HSM */
    std::string pin = iso0Extract(clear, pan);
    std::memset(clear, 0, sizeof(clear));
    if (pin.empty()) return "";
    return computePvv(pan, pin);                 /* clear PIN out of scope after this */
}

std::string macGenerate(const std::string& msg, const std::string& keyName) {
    const uint8_t* k = resolveKey(keyName);
    if (!k) return "";
    std::string m = msg;
    while (m.size() % 16 != 0) m += '\0';    /* zero pad (lab; real uses ISO 9797) */
    uint8_t prev[16] = {0}, blk[16], enc[16];
    for (size_t off = 0; off < m.size(); off += 16) {
        for (int i = 0; i < 16; ++i) blk[i] = (uint8_t)m[off + i] ^ prev[i];   /* CBC chaining */
        aes128_encrypt_block(k, blk, enc);
        std::memcpy(prev, enc, 16);
    }
    return toHex(prev, 8);                    /* 8-byte MAC -> 16 hex */
}

bool macVerify(const std::string& msg, const std::string& macHex, const std::string& keyName) {
    return macGenerate(msg, keyName) == macHex;
}

bool selftest() {
    if (!aes_selftest()) return false;
    const std::string pan = "4000000000000000", pin = "1234";
    /* EPP encrypts under TPK; switch translates to ZPK; issuer verifies via PVV. */
    std::string tpkBlk = encryptPinBlock(pin, pan, "TPK");
    std::string zpkBlk = translatePinBlock(tpkBlk, "TPK", "ZPK");
    std::string pvv    = computePvv(pan, pin);
    if (!verifyPin(zpkBlk, pan, pvv)) return false;          /* correct PIN passes */
    std::string wrongPvv = computePvv(pan, "9999");
    if (verifyPin(zpkBlk, pan, wrongPvv)) return false;      /* wrong PVV fails    */
    /* MAC round trip + tamper detection */
    std::string mac = macGenerate("hello-iso8583");
    if (!macVerify("hello-iso8583", mac)) return false;
    if (macVerify("hello-iso8584", mac)) return false;       /* tamper -> mismatch */
    return true;
}

} /* namespace hsm */
