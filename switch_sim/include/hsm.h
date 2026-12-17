/*
 * hsm.h — a Hardware Security Module model (the payments trust anchor).
 * ---------------------------------------------------------------------------
 * Models what a real HSM does, using genuine AES-128 (aes.h) under clearly
 * labeled NON-SECRET lab keys. The security *property* is faithful: clear PINs
 * and keys never leave these functions — callers only ever handle ciphertext,
 * PVVs, and MACs.
 *
 * Key relationships modeled (real names):
 *   TPK  Terminal PIN Key   — shared EPP <-> acquirer; PIN block encrypted here
 *   ZPK  Zone PIN Key       — shared acquirer <-> issuer; PIN block re-enciphered
 *   ZAK  Zone Auth Key      — shared acquirer <-> issuer; message MAC
 *   PVK  PIN Verification Key— issuer-only; computes the PVV to verify a PIN
 *
 * In reality each party's HSM holds only its own keys, distributed by key
 * ceremony (TR-31 blocks); here one keystore stands in, clearly noted.
 */
#ifndef HSM_H
#define HSM_H
#include <string>

namespace hsm {

/* Key Check Value: AES(key, 0) truncated — how you verify two sites loaded the
 * same key without revealing it. */
std::string kcv(const std::string& keyName);

/* EPP side: build an ISO-9564 PIN block from (pin, pan) and encrypt under key.
 * The clear PIN exists only inside this call. Returns 32 hex chars (AES block). */
std::string encryptPinBlock(const std::string& pin, const std::string& pan,
                            const std::string& keyName);

/* Switch side: re-encipher a PIN block from one key to another WITHOUT ever
 * exposing the clear PIN (decrypt-then-encrypt happens inside the HSM). */
std::string translatePinBlock(const std::string& blockHex,
                              const std::string& fromKey, const std::string& toKey);

/* Issuer personalization: the PIN Verification Value stored for a card. */
std::string computePvv(const std::string& pan, const std::string& pin);

/* Issuer side: verify a PIN block (enciphered under ZPK) against a stored PVV.
 * Decrypts, recovers the PIN, recomputes the PVV, compares — all in-HSM. */
bool verifyPin(const std::string& blockHexUnderZpk, const std::string& pan,
               const std::string& storedPvv);

/* Issuer, for PIN change: derive a NEW PVV from an enciphered new-PIN block.
 * The clear PIN is recovered and used only inside the HSM. "" if malformed. */
std::string computePvvFromBlock(const std::string& blockHexUnderZpk, const std::string& pan);

/* Message authentication (AES-CBC-MAC, 8-byte MAC as 16 hex chars). */
std::string macGenerate(const std::string& msg, const std::string& keyName = "ZAK");
bool        macVerify(const std::string& msg, const std::string& macHex,
                      const std::string& keyName = "ZAK");

bool selftest();

} /* namespace hsm */
#endif /* HSM_H */
