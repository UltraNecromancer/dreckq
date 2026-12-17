// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * tr31.h — TR-31 / ANSI X9.143 key block (wrap a key for secure interchange).
 * ---------------------------------------------------------------------------
 * A key block lets two parties exchange a cryptographic key WITHOUT ever putting
 * it on the wire in the clear: the key is encrypted under a Key Block Protection
 * Key (KBPK) and the whole block is MAC-bound, so its usage/algorithm can't be
 * changed and a wrong KBPK or any tampering makes unwrap fail.
 *
 * Structure modeled: a 16-char header (version, length, key usage, algorithm,
 * mode of use, key version, exportability, ...) + encrypted key data + MAC.
 * Real AES; the KBEK/KBAK derivation from the KBPK is simplified vs. the exact
 * X9.143 CMAC binding method (labeled). The properties are faithful.
 */
#ifndef TR31_H
#define TR31_H
#include <string>
#include <cstdint>

namespace tr31 {
    /* Wrap `key` (keyLen bytes) under the KBPK. usage e.g. "P0" (PIN key), "M0"
     * (MAC key), "K0" (key-encryption key); algo 'A'=AES; mode 'E'/'D'/'B'/'N'. */
    std::string wrap(const uint8_t kbpk[16], const uint8_t* key, int keyLen,
                     const std::string& usage, char algo, char mode, int kvn);

    /* Unwrap: verify the MAC (fails on tamper / wrong KBPK), then decrypt the
     * key. Returns true and fills keyOut/keyLenOut on success. */
    bool unwrap(const uint8_t kbpk[16], const std::string& block,
                uint8_t* keyOut, int& keyLenOut);

    /* Parse the human-readable header fields (for logging). */
    std::string header(const std::string& block);
}

#endif /* TR31_H */
