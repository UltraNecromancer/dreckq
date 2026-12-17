// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * iso8583.h — a compact but realistic ISO 8583 message engine (1987 ASCII profile)
 * ---------------------------------------------------------------------------
 * ISO 8583 is the interbank standard for card-originated financial messages — the
 * language an acquirer switch speaks to a card issuer. This engine models the real
 * structure: a 4-char MTI, an 8-byte primary bitmap (+ optional secondary), and a
 * table of data elements with fixed / LLVAR / LLLVAR encodings.
 *
 * Profile choices (all valid ISO 8583 variants, picked for clarity/debuggability):
 *   - ASCII numeric fields (each digit a byte), not packed BCD.
 *   - Binary 8-byte bitmap (shown as hex in logs).
 *   - 2-digit LLVAR / 3-digit LLLVAR ASCII length prefixes.
 *
 * This is closed-loop teaching infrastructure: the switch and issuer here only ever
 * talk to each other. It is not wired to, and not wire-compatible with, any real
 * terminal, host, or network.
 */
#ifndef ISO8583_H
#define ISO8583_H

#include <string>
#include <map>

/* Data-element encodings we support. */
enum IsoType {
    ISO_N,       /* fixed-length numeric (left-padded with '0')      */
    ISO_ANS,     /* fixed-length alphanumeric-special (right-padded ' ') */
    ISO_B,       /* fixed-length binary-as-hex (e.g. PIN block)       */
    ISO_LLVAR,   /* variable, 2-digit ASCII length prefix            */
    ISO_LLLVAR   /* variable, 3-digit ASCII length prefix            */
};

struct FieldDef {
    int         num;
    IsoType     type;
    int         len;     /* fixed length, or max length for LL/LLL */
    const char* name;
};

/* Look up the definition for a data element (nullptr if unsupported here). */
const FieldDef* IsoFieldDef(int num);

class IsoMessage {
public:
    IsoMessage() {}
    explicit IsoMessage(const std::string& mti) : mti_(mti) {}

    void setMti(const std::string& mti) { mti_ = mti; }
    const std::string& mti() const { return mti_; }

    void set(int field, const std::string& value) { fields_[field] = value; }
    void setNum(int field, long value);                 /* convenience for N fields */
    void unset(int field) { fields_.erase(field); }     /* used for MAC over msg-minus-F64 */
    bool has(int field) const { return fields_.count(field) != 0; }
    std::string get(int field) const;
    long getNum(int field) const;

    /* Serialize to the on-the-wire byte string (MTI + bitmap + elements). */
    std::string pack() const;

    /* Parse a wire byte string into a message. */
    static IsoMessage parse(const std::string& buf);

    /* Hex of the (computed) bitmap, for logging. */
    std::string bitmapHex() const;

    /* Human-readable field dump, for logging. */
    std::string dump() const;

private:
    std::string             mti_;
    std::map<int, std::string> fields_;
};

#endif /* ISO8583_H */
