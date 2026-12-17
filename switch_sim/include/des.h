// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * des.h — DES and Triple-DES (EDE) block cipher, 64-bit block.
 * Used to offer the *real* EMV cipher (3DES) alongside the lab's AES path.
 * Clean-room from the published FIPS 46-3 tables; lab/test keys only.
 */
#ifndef DES_H
#define DES_H
#include <cstdint>

void des_encrypt_block(const uint8_t key[8], const uint8_t in[8], uint8_t out[8]);
void des_decrypt_block(const uint8_t key[8], const uint8_t in[8], uint8_t out[8]);

/* Triple-DES EDE, two-key (16-byte key: K1||K2, K3=K1). */
void des3_encrypt_block(const uint8_t key16[16], const uint8_t in[8], uint8_t out[8]);
void des3_decrypt_block(const uint8_t key16[16], const uint8_t in[8], uint8_t out[8]);

#endif /* DES_H */
