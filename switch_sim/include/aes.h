// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * aes.h — AES-128 single-block ECB (from scratch, no external crypto deps).
 * ---------------------------------------------------------------------------
 * Used by the HSM model to do real PIN-block encryption/translation and MAC.
 * Verified against the FIPS-197 known-answer vector (see aes_selftest()).
 * This is genuine AES — the keys it runs under are the only "toy" part, and
 * those are clearly-labeled non-secret lab keys (see hsm.cpp).
 */
#ifndef AES_H
#define AES_H
#include <cstdint>

void aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);
void aes128_decrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);

/* Returns true iff the FIPS-197 test vector passes. */
bool aes_selftest();

#endif /* AES_H */
