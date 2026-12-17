// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * crypto_capi.cpp — a tiny C ABI so the C# ATM GUI can produce a real PIN block
 * without reimplementing crypto (PIN crypto stays in C++, matching the stack).
 * Built into labcrypto.dll / liblabcrypto.so.
 */
#include "hsm.h"
#include "emv.h"
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
  #define LABEXPORT extern "C" __declspec(dllexport)
#else
  #define LABEXPORT extern "C"
#endif

/* Encrypt an ISO-9564 PIN block for (pin, pan) under the Terminal PIN Key.
 * `out` must hold at least 33 bytes; receives 32 hex chars + NUL. */
LABEXPORT void xfs_pin_block(const char* pin, const char* pan, char* out) {
    std::string b = hsm::encryptPinBlock(pin ? pin : "", pan ? pan : "", "TPK");
    std::strncpy(out, b.c_str(), 32);
    out[32] = '\0';
}

/* ---- EMV chip: let the C# terminal read a chip card and get an ARQC ----
 * The GUI calls this at the "insert chip card" step: it performs application
 * selection + first GENERATE AC and returns the ATC and the ARQC (the card's
 * cryptogram over the amount). `arqcOut` must hold >= 17 bytes. */
LABEXPORT unsigned xfs_emv_arqc(const char* pan, long amountCents, unsigned un, unsigned* atcOut, char* arqcOut) {
    EmvCard card(pan ? pan : "");
    card.selectApplication();
    unsigned short atc = 0; std::string arqc;
    card.generateAC(emv::buildCdol1(amountCents, (uint32_t)un), atc, arqc);
    if (atcOut) *atcOut = atc;
    std::strncpy(arqcOut, arqc.c_str(), 16); arqcOut[16] = '\0';
    return atc;
}

/* Terminal-side ARPC check after the issuer replies (issuer authentication).
 * Returns 1 if the issuer's ARPC verifies, else 0. */
LABEXPORT int xfs_emv_verify_arpc(const char* pan, unsigned atc, const char* arqcHex,
                                  const char* arpcHex, const char* arc) {
    return emv::verifyArpc(pan ? pan : "", (uint16_t)atc,
                           arqcHex ? arqcHex : "", arpcHex ? arpcHex : "", arc ? arc : "") ? 1 : 0;
}
