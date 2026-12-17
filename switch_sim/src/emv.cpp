// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/* emv.cpp — EMV cryptogram flow over real AES-128 or 3DES (see emv.h). */
#include "emv.h"
#include "aes.h"
#include "des.h"
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <fstream>

namespace {

/* clearly-labeled NON-SECRET lab Issuer Master Key */
const uint8_t K_IMK[16] = {0x49,0x4D,0x4B,0x05,0xC0,0xFF,0xEE,0x00,0xDE,0xAD,0xBE,0xEF,0x12,0x34,0x56,0x78};

int nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}
std::string toHex(const uint8_t* b, int n) {
    static const char* H = "0123456789ABCDEF";
    std::string s; for (int i = 0; i < n; ++i) { s += H[b[i] >> 4]; s += H[b[i] & 0xF]; } return s;
}
void fromHex(const std::string& h, uint8_t* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = (uint8_t)((nib(h[2*i]) << 4) | nib(h[2*i+1]));
}

/* AES-CBC-MAC over data, 8-byte tag. */
std::string cbcMac8(const uint8_t key[16], const std::vector<uint8_t>& data) {
    std::vector<uint8_t> m = data;
    while (m.size() % 16 != 0) m.push_back(0x00);           /* zero pad (lab) */
    uint8_t prev[16] = {0}, blk[16], enc[16];
    for (size_t off = 0; off < m.size(); off += 16) {
        for (int i = 0; i < 16; ++i) blk[i] = m[off + i] ^ prev[i];
        aes128_encrypt_block(key, blk, enc);
        std::memcpy(prev, enc, 16);
    }
    return toHex(prev, 8);
}

/* 3DES-CBC-MAC over data, 8-byte block/tag (the real EMV MAC). */
std::string cbcMac3des8(const uint8_t key[16], const std::vector<uint8_t>& data) {
    std::vector<uint8_t> m = data;
    while (m.size() % 8 != 0) m.push_back(0x00);
    uint8_t prev[8] = {0}, blk[8], enc[8];
    for (size_t off = 0; off < m.size(); off += 8) {
        for (int i = 0; i < 8; ++i) blk[i] = m[off + i] ^ prev[i];
        des3_encrypt_block(key, blk, enc);
        std::memcpy(prev, enc, 8);
    }
    return toHex(prev, 8);
}

bool g_use3des = false;
bool g_cfgDone = false;

std::string lower(std::string s) { for (size_t i = 0; i < s.size(); ++i) s[i] = (char)std::tolower((unsigned char)s[i]); return s; }
std::string trim(std::string s) {
    size_t a = s.find_first_not_of(" \t\r\n"); if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n"); return s.substr(a, b - a + 1);
}
void applyCipher(const std::string& v) {
    std::string s = lower(trim(v));
    g_use3des = (s.find("3des") != std::string::npos || s == "on" || s == "1" || s == "true" || s == "yes");
}

} /* anonymous namespace */

namespace emv {

const uint8_t* issuerMasterKey() { return K_IMK; }

/* MK = AES(IMK, block(rightmost 16 PAN digits)). (Lab; real EMV = 3DES Option A.) */
void deriveMK(const uint8_t imk[16], const std::string& pan, uint8_t mk[16]) {
    std::string d;
    for (size_t i = 0; i < pan.size(); ++i) if (pan[i] >= '0' && pan[i] <= '9') d += pan[i];
    std::string r16 = d.size() >= 16 ? d.substr(d.size() - 16) : std::string(16 - d.size(), '0') + d;
    uint8_t in[16];
    for (int i = 0; i < 16; ++i) in[i] = (uint8_t)r16[i];
    aes128_encrypt_block(imk, in, mk);
}

/* SK = AES(MK, block with ATC). (Lab; real EMV = Common Session Key derivation.) */
void deriveSK(const uint8_t mk[16], uint16_t atc, uint8_t sk[16]) {
    uint8_t in[16]; std::memset(in, 0, 16);
    in[0] = (uint8_t)(atc >> 8); in[1] = (uint8_t)(atc & 0xFF);
    in[2] = 0xF0;                                          /* domain separation tag */
    aes128_encrypt_block(mk, in, sk);
}

/* Read the EMV cipher from config so ALL processes (issuer, terminal,
 * emv_demo, labcrypto/GUI) agree. Order: env LAB_EMV_3DES, then the file
 * (LAB_EMV_CONF or ./emv.conf) key `cipher = aes|3des`. Default: AES. */
void loadConfig(const std::string& path) {
    g_cfgDone = true;
    const char* e = std::getenv("LAB_EMV_3DES");
    if (e && *e) { applyCipher(e); return; }
    std::string file = path;
    if (file.empty()) { const char* c = std::getenv("LAB_EMV_CONF"); file = (c && *c) ? std::string(c) : std::string("emv.conf"); }
    std::ifstream in(file.c_str());
    if (!in) return;                          /* no file -> AES default */
    std::string line;
    while (std::getline(in, line)) {
        size_t h = line.find('#'); if (h != std::string::npos) line = line.substr(0, h);
        size_t eq = line.find('=');  if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (k == "cipher" || k == "emv_cipher" || k == "3des") applyCipher(v);
    }
}

static void ensureConfig() { if (!g_cfgDone) loadConfig(""); }

std::string arqc(const uint8_t sk[16], const std::vector<uint8_t>& txnData) {
    ensureConfig();
    return g_use3des ? cbcMac3des8(sk, txnData) : cbcMac8(sk, txnData);
}

/* ARPC method 1: ARPC = ENC(SK, ARQC XOR ARC) truncated to 8 bytes. */
std::string arpc(const uint8_t sk[16], const std::string& arqcHex, const std::string& arc) {
    ensureConfig();
    uint8_t a[8]; fromHex(arqcHex, a, 8);
    uint8_t arcb[8]; std::memset(arcb, 0, 8);
    for (size_t i = 0; i < arc.size() && i < 8; ++i) arcb[i] = (uint8_t)arc[i];
    uint8_t x[8]; for (int i = 0; i < 8; ++i) x[i] = a[i] ^ arcb[i];
    if (g_use3des) { uint8_t o[8]; des3_encrypt_block(sk, x, o); return toHex(o, 8); }
    uint8_t in[16]; std::memset(in, 0, 16); std::memcpy(in, x, 8);
    uint8_t out[16]; aes128_encrypt_block(sk, in, out);
    return toHex(out, 8);
}

void useTripleDes(bool on) { g_use3des = on; g_cfgDone = true; }   /* explicit override wins */

bool selfTest3des() {   /* FIPS 46-3 single-DES known-answer test */
    const uint8_t key[8] = {0x13,0x34,0x57,0x79,0x9B,0xBC,0xDF,0xF1};
    const uint8_t pt[8]  = {0x01,0x23,0x45,0x67,0x89,0xAB,0xCD,0xEF};
    const uint8_t exp[8] = {0x85,0xE8,0x13,0x54,0x0F,0x0A,0xB4,0x05};
    uint8_t out[8]; des_encrypt_block(key, pt, out);
    for (int i = 0; i < 8; ++i) if (out[i] != exp[i]) return false;
    return true;
}

bool issuerValidate(const std::string& pan, uint16_t atc, const std::string& arqcHex,
                    const std::vector<uint8_t>& txnData, const std::string& arc,
                    std::string& arpcOut) {
    uint8_t mk[16], sk[16];
    deriveMK(K_IMK, pan, mk);
    deriveSK(mk, atc, sk);
    std::vector<uint8_t> in = txnData;                    /* same input the card MAC'd */
    in.push_back((uint8_t)(atc >> 8)); in.push_back((uint8_t)(atc & 0xFF));
    if (arqc(sk, in) != arqcHex) return false;            /* card not authenticated */
    arpcOut = arpc(sk, arqcHex, arc);
    return true;
}

/* Canonical CDOL1 — must match on the terminal and the issuer (they compare a
 * MAC over these exact bytes). Only the amount and unpredictable number vary. */
std::vector<uint8_t> buildCdol1(long amountCents, uint32_t un) {
    std::vector<uint8_t> d;
    /* 9F02 Amount Authorized */
    d.push_back((amountCents >> 24) & 0xFF); d.push_back((amountCents >> 16) & 0xFF);
    d.push_back((amountCents >> 8) & 0xFF);  d.push_back(amountCents & 0xFF);
    /* 5F2A Transaction Currency (840) */               d.push_back(0x08); d.push_back(0x40);
    /* 9F1A Terminal Country (840) */                   d.push_back(0x08); d.push_back(0x40);
    /* 95 Terminal Verification Results */              for (int i = 0; i < 5; ++i) d.push_back(0x00);
    /* 9A Transaction Date (YYMMDD) */                  d.push_back(0x30); d.push_back(0x09); d.push_back(0x15);
    /* 9C Transaction Type (01 = withdrawal) */         d.push_back(0x01);
    /* 9F37 Unpredictable Number */
    d.push_back((un >> 24) & 0xFF); d.push_back((un >> 16) & 0xFF);
    d.push_back((un >> 8) & 0xFF);  d.push_back(un & 0xFF);
    /* 82 Application Interchange Profile */            d.push_back(0x39); d.push_back(0x00);
    return d;
}

bool verifyArpc(const std::string& pan, uint16_t atc, const std::string& arqcHex,
                const std::string& arpcHex, const std::string& arc) {
    uint8_t mk[16], sk[16];
    deriveMK(K_IMK, pan, mk);
    deriveSK(mk, atc, sk);
    return arpc(sk, arqcHex, arc) == arpcHex;
}

/* labelled NON-SECRET issuer static-data key (stands in for the issuer RSA key) */
static const uint8_t K_SDA[16] = {0x5D,0xA0,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xAA,0xBB,0xCC,0xDD,0xEE};

std::string signStaticData(const std::string& pan) {
    /* "static data" = PAN + fixed application data (expiry, AIP...) */
    std::vector<uint8_t> d(pan.begin(), pan.end());
    const uint8_t appData[] = {0x5F,0x24,0x30,0x09,0x30,  /* expiry 2030-09 */ 0x82,0x39,0x00};
    d.insert(d.end(), appData, appData + sizeof(appData));
    return cbcMac8(K_SDA, d);
}
bool verifyStaticData(const std::string& pan, const std::string& sigHex) {
    return signStaticData(pan) == sigHex;   /* terminal recomputes with the (public-verifiable) key */
}

} /* namespace emv */

/* ------------------------------ EmvCard --------------------------------- */
EmvCard::EmvCard(const std::string& pan) : pan_(pan), atc_(0) {
    emv::deriveMK(emv::issuerMasterKey(), pan_, mk_);      /* personalized with MK */
    std::memset(lastSk_, 0, 16);
}

std::vector<std::string> EmvCard::aids() const {
    std::vector<std::string> v;
    v.push_back("A0000000031010");   /* Visa (priority 1)      */
    v.push_back("A0000000041010");   /* Mastercard (priority 2)*/
    return v;
}
std::string EmvCard::selectApplication() const { return aids().front(); }

void EmvCard::generateAC(const std::vector<uint8_t>& txnData, uint16_t& atcOut, std::string& arqcOut) {
    atc_++;                                               /* Application Transaction Counter */
    emv::deriveSK(mk_, atc_, lastSk_);
    std::vector<uint8_t> in = txnData;                    /* ARQC binds CDOL1 data + the ATC */
    in.push_back((uint8_t)(atc_ >> 8)); in.push_back((uint8_t)(atc_ & 0xFF));
    lastArqc_ = emv::arqc(lastSk_, in);
    atcOut = atc_; arqcOut = lastArqc_;
}

bool EmvCard::verifyARPC(const std::string& arpcHex, const std::string& arc) {
    return emv::arpc(lastSk_, lastArqc_, arc) == arpcHex; /* issuer authenticated? */
}
