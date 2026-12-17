/*
 * emv.h — EMV contact-chip cryptogram flow (the deepest gap).
 * ---------------------------------------------------------------------------
 * Models a real EMV online transaction: application selection, ICC master +
 * session key derivation, the card's ARQC (proves the card is genuine), the
 * issuer's ARPC (proves the issuer is genuine), and ARPC verification -> TC.
 *
 * Uses real AES-128 (aes.h) under clearly-labeled NON-SECRET lab keys. The
 * cipher choices are simplified vs. the standard (real EMV uses 3DES Option A
 * key derivation and Common Session Keys); the *structure and the security
 * properties* are faithful: the ARQC binds the transaction data, so tampering
 * with the amount makes validation fail, and issuer authentication is mutual.
 */
#ifndef EMV_H
#define EMV_H
#include <string>
#include <vector>
#include <cstdint>

namespace emv {
    const uint8_t* issuerMasterKey();                                  /* IMK (lab) */
    void deriveMK(const uint8_t imk[16], const std::string& pan, uint8_t mk[16]);
    void deriveSK(const uint8_t mk[16], uint16_t atc, uint8_t sk[16]);
    std::string arqc(const uint8_t sk[16], const std::vector<uint8_t>& txnData);      /* 16 hex */
    std::string arpc(const uint8_t sk[16], const std::string& arqcHex, const std::string& arc);
    /* Issuer host: re-derive keys from IMK+PAN, validate the ARQC, and (on
     * success) produce the ARPC. Returns true if the ARQC is authentic. */
    bool issuerValidate(const std::string& pan, uint16_t atc, const std::string& arqcHex,
                        const std::vector<uint8_t>& txnData, const std::string& arc,
                        std::string& arpcOut);

    /* Canonical CDOL1 transaction-data builder — the SAME bytes the terminal
     * MACs and the issuer re-MACs (they must agree, so it lives here). Binds
     * the amount + unpredictable number (currency/country/date/type fixed). */
    std::vector<uint8_t> buildCdol1(long amountCents, uint32_t unpredictable);

    /* Terminal-side (stateless) ARPC check: re-derive SK from PAN+ATC and
     * confirm the issuer's ARPC = issuer authentication. */
    bool verifyArpc(const std::string& pan, uint16_t atc, const std::string& arqcHex,
                    const std::string& arpcHex, const std::string& arc);

    /* Offline data authentication (SDA), simplified: the card is personalized
     * with SIGNED STATIC DATA and the terminal verifies it OFFLINE (before going
     * online) to prove the card data wasn't altered. Real EMV signs with the
     * issuer's RSA key under a CA; here an AES-CBC-MAC under a labelled lab key
     * stands in for the signature — same property (tamper-evident card data),
     * simpler primitive. */
    std::string signStaticData(const std::string& pan);                       /* personalization */
    bool        verifyStaticData(const std::string& pan, const std::string& sigHex);  /* terminal */

    /* Switch the ARQC/ARPC cipher to real EMV 3DES-EDE (default is the lab's AES). */
    void useTripleDes(bool on);
    bool selfTest3des();     /* DES known-answer test (FIPS 46-3 vector) */

    /* Load the cipher choice from config (env LAB_EMV_3DES, else `cipher=aes|3des`
     * in LAB_EMV_CONF or ./emv.conf). Read lazily on first EMV op if never called. */
    void loadConfig(const std::string& path = "");
}

/* The chip card (personalized with a master key derived from the IMK + PAN). */
class EmvCard {
public:
    explicit EmvCard(const std::string& pan);
    std::vector<std::string> aids() const;          /* candidate applications */
    std::string selectApplication() const;          /* highest-priority AID   */
    uint16_t atc() const { return atc_; }
    /* First GENERATE AC: increment ATC, derive the session key, return the ARQC. */
    void generateAC(const std::vector<uint8_t>& txnData, uint16_t& atcOut, std::string& arqcOut);
    /* Second GENERATE AC / External Authenticate: verify the ARPC = issuer auth. */
    bool verifyARPC(const std::string& arpcHex, const std::string& arc);

private:
    std::string pan_;
    uint8_t     mk_[16];
    uint16_t    atc_;
    std::string lastArqc_;
    uint8_t     lastSk_[16];
};

#endif /* EMV_H */
