/* iso8583.cpp — implementation of the ISO 8583 engine (see iso8583.h). */
#include "iso8583.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>

/* ---- supported data elements (an ATM-withdrawal-relevant subset) ---------- */
static const FieldDef kFields[] = {
    {  2, ISO_LLVAR,  19, "PAN" },
    {  3, ISO_N,       6, "Processing code" },
    {  4, ISO_N,      12, "Amount, transaction (minor units)" },
    {  7, ISO_N,      10, "Transmission date & time (MMDDhhmmss)" },
    { 11, ISO_N,       6, "STAN (system trace audit number)" },
    { 12, ISO_N,       6, "Time, local (hhmmss)" },
    { 13, ISO_N,       4, "Date, local (MMDD)" },
    { 24, ISO_N,       3, "Function code / NII" },
    { 32, ISO_LLVAR,  11, "Acquiring institution ID" },
    { 35, ISO_LLVAR,  37, "Track 2 data" },
    { 37, ISO_ANS,    12, "Retrieval reference number" },
    { 38, ISO_ANS,     6, "Authorization ID response" },
    { 39, ISO_ANS,     2, "Response code" },
    { 41, ISO_ANS,     8, "Card acceptor terminal ID" },
    { 42, ISO_ANS,    15, "Card acceptor ID (merchant/acquirer)" },
    { 49, ISO_N,       3, "Currency code, transaction" },
    { 52, ISO_B,      32, "PIN data (AES-enciphered PIN block, hex)" },
    { 53, ISO_B,      32, "Security data (new PIN block, for PIN change)" },
    { 54, ISO_LLLVAR,120, "Additional amounts (e.g. available balance)" },
    { 55, ISO_LLLVAR,255, "ICC data (EMV cryptogram: ARQC/ATC/UN, ARPC)" },
    { 64, ISO_B,      16, "Message authentication code (MAC)" },
    { 70, ISO_N,       3, "Network management information code" },
    {103, ISO_LLVAR,  28, "Account identification 2 (transfer target)" },
};

const FieldDef* IsoFieldDef(int num) {
    for (size_t i = 0; i < sizeof(kFields) / sizeof(kFields[0]); ++i)
        if (kFields[i].num == num) return &kFields[i];
    return 0;
}

/* ---- small encoding helpers ---------------------------------------------- */
static std::string padNum(const std::string& v, int len) {
    if ((int)v.size() >= len) return v.substr(v.size() - len);   /* keep low digits */
    return std::string(len - v.size(), '0') + v;
}
static std::string padAns(const std::string& v, int len) {
    if ((int)v.size() >= len) return v.substr(0, len);
    return v + std::string(len - v.size(), ' ');
}
static std::string lenPrefix(size_t n, int digits) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%0*d", digits, (int)n);
    return std::string(buf);
}

void IsoMessage::setNum(int field, long value) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%ld", value);
    fields_[field] = buf;
}

std::string IsoMessage::get(int field) const {
    std::map<int, std::string>::const_iterator it = fields_.find(field);
    if (it == fields_.end()) return "";
    std::string v = it->second;
    const FieldDef* d = IsoFieldDef(field);
    /* trim padding for the caller's convenience */
    if (d && d->type == ISO_ANS) {
        size_t e = v.find_last_not_of(' ');
        v = (e == std::string::npos) ? "" : v.substr(0, e + 1);
    }
    return v;
}

long IsoMessage::getNum(int field) const {
    std::string v = get(field);
    return v.empty() ? 0 : std::strtol(v.c_str(), 0, 10);
}

/* ---- bitmap helpers ------------------------------------------------------ */
static void setBit(unsigned char* bmp, int field) {
    int idx = (field - 1) / 8, bit = (field - 1) % 8;
    bmp[idx] |= (unsigned char)(0x80 >> bit);
}
static bool getBit(const unsigned char* bmp, int field) {
    int idx = (field - 1) / 8, bit = (field - 1) % 8;
    return (bmp[idx] & (unsigned char)(0x80 >> bit)) != 0;
}

std::string IsoMessage::bitmapHex() const {
    unsigned char bmp[16]; std::memset(bmp, 0, sizeof(bmp));
    bool secondary = false;
    for (std::map<int,std::string>::const_iterator it = fields_.begin(); it != fields_.end(); ++it)
        if (it->first > 64) secondary = true;
    if (secondary) setBit(bmp, 1);
    for (std::map<int,std::string>::const_iterator it = fields_.begin(); it != fields_.end(); ++it)
        setBit(bmp, it->first);
    int n = secondary ? 16 : 8;
    std::string out;
    char h[3];
    for (int i = 0; i < n; ++i) { std::snprintf(h, sizeof(h), "%02X", bmp[i]); out += h; }
    return out;
}

/* ---- pack ---------------------------------------------------------------- */
std::string IsoMessage::pack() const {
    std::string out = mti_;

    unsigned char bmp[16]; std::memset(bmp, 0, sizeof(bmp));
    bool secondary = false;
    for (std::map<int,std::string>::const_iterator it = fields_.begin(); it != fields_.end(); ++it)
        if (it->first > 64) secondary = true;
    if (secondary) setBit(bmp, 1);
    for (std::map<int,std::string>::const_iterator it = fields_.begin(); it != fields_.end(); ++it)
        setBit(bmp, it->first);
    out.append(reinterpret_cast<char*>(bmp), secondary ? 16 : 8);

    int maxField = secondary ? 128 : 64;
    for (int n = 2; n <= maxField; ++n) {
        std::map<int,std::string>::const_iterator it = fields_.find(n);
        if (it == fields_.end()) continue;
        const FieldDef* d = IsoFieldDef(n);
        const std::string& v = it->second;
        if (!d) { out += lenPrefix(v.size(), 3) + v; continue; }   /* unknown -> LLLVAR */
        switch (d->type) {
        case ISO_N:      out += padNum(v, d->len); break;
        case ISO_ANS:
        case ISO_B:      out += padAns(v, d->len); break;
        case ISO_LLVAR:  out += lenPrefix(v.size(), 2) + v; break;
        case ISO_LLLVAR: out += lenPrefix(v.size(), 3) + v; break;
        }
    }
    return out;
}

/* ---- parse --------------------------------------------------------------- */
static int readIntFixed(const std::string& b, size_t p, int digits) {
    if (p + digits > b.size()) return 0;
    return std::atoi(b.substr(p, digits).c_str());
}

IsoMessage IsoMessage::parse(const std::string& buf) {
    IsoMessage m;
    if (buf.size() < 12) return m;                 /* need at least MTI + primary bitmap */
    size_t p = 0;
    m.mti_ = buf.substr(0, 4); p = 4;

    unsigned char bmp[16]; std::memset(bmp, 0, sizeof(bmp));
    std::memcpy(bmp, buf.data() + p, 8); p += 8;
    int maxField = 64;
    if (getBit(bmp, 1) && buf.size() >= p + 8) {
        std::memcpy(bmp + 8, buf.data() + p, 8); p += 8; maxField = 128;
    }

    for (int n = 2; n <= maxField; ++n) {
        if (!getBit(bmp, n)) continue;
        const FieldDef* d = IsoFieldDef(n);
        if (!d) {                                  /* unknown -> assume LLLVAR */
            int l = readIntFixed(buf, p, 3); p += 3;
            m.fields_[n] = buf.substr(p, l); p += l;
            continue;
        }
        switch (d->type) {
        case ISO_N:
        case ISO_ANS:
        case ISO_B:
            m.fields_[n] = buf.substr(p, d->len); p += d->len; break;
        case ISO_LLVAR: {
            int l = readIntFixed(buf, p, 2); p += 2;
            m.fields_[n] = buf.substr(p, l); p += l; break;
        }
        case ISO_LLLVAR: {
            int l = readIntFixed(buf, p, 3); p += 3;
            m.fields_[n] = buf.substr(p, l); p += l; break;
        }
        }
    }
    return m;
}

/* ---- dump ---------------------------------------------------------------- */
std::string IsoMessage::dump() const {
    std::string out = "MTI=" + mti_ + " bitmap=" + bitmapHex() + "\n";
    char line[256];
    for (std::map<int,std::string>::const_iterator it = fields_.begin(); it != fields_.end(); ++it) {
        const FieldDef* d = IsoFieldDef(it->first);
        std::snprintf(line, sizeof(line), "   F%-3d %-38s = [%s]",
                      it->first, d ? d->name : "(unknown)", it->second.c_str());
        out += line; out += "\n";
    }
    return out;
}
