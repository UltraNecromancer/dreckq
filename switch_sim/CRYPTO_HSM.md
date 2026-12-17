# Phase 1 — Crypto + HSM + MAC (the relational backbone)

This adds the cryptographic trust relationships that make the components *mutually
authenticated* instead of merely talking. Real **AES-128** (from scratch, FIPS-197
verified), an **HSM** model, real **PIN-block translation**, **PVV** PIN verification, and
a **message MAC** on every switch↔issuer message.

## The key web (who shares what)

```
   EPP ───TPK───► SWITCH/HSM ───ZPK───► ISSUER/HSM
    │  (PIN block)      │ translate         │  verify PIN (PVV)
    └───────────────────┴───────ZAK─────────┘  MAC every message
                     (shared auth key)
```

| Key | Shared between | Used for | KCV |
|-----|----------------|----------|-----|
| **TPK** Terminal PIN Key | EPP ↔ acquirer | encrypt the PIN block at the terminal | `8C257F` |
| **ZPK** Zone PIN Key | acquirer ↔ issuer | re-enciphered PIN block on the wire | `92AEF4` |
| **ZAK** Zone Auth Key | acquirer ↔ issuer | MAC over each ISO 8583 message | `F644D4` |
| **PVK** PIN Verify Key | issuer only | compute the PVV to verify a PIN | `EB4A1D` |

(KCV = AES(key, 0) truncated — how two sites confirm they loaded the same key without
revealing it. These are **non-secret lab keys**; never use them anywhere real.)

## The three flows

### 1. PIN block encryption + translation (clear PIN never in software)
- **Terminal:** the EPP builds an ISO-9564 block from (PIN, PAN) and AES-encrypts it under
  **TPK**. Only ciphertext leaves. (`hsm::encryptPinBlock`)
- **Switch:** its HSM **translates** the block TPK→ZPK — decrypt-then-reencrypt *inside the
  HSM*, clear PIN never exposed. (`hsm::translatePinBlock`)
- **Issuer:** its HSM decrypts under ZPK, recovers the PIN, computes the **PVV**, and
  compares to the card's stored PVV. Wrong PIN → response code **55**. The clear PIN exists
  only inside `hsm::verifyPin` and is wiped on return.

Proven: correct PIN 1234 → `00`; a validly-formed block for the *wrong* PIN → `55`
(because PVV verification is against the card's stored value, not the block's shape).

### 2. Message authentication (MAC)
Every 0200/0210/0400/0410 carries a **MAC in field 64**, computed with AES-CBC-MAC under
**ZAK** over all other fields. The receiver recomputes and compares; a single bit flipped
in transit → mismatch → the message is rejected with code **A1**. (`hsm::macGenerate` /
`macVerify`; tamper detection proven in `hsm::selftest`.)

### 3. PVV (PIN Verification Value)
At "card personalization," the issuer stores `computePvv(PAN, PIN)` per card (Visa-PVV-style:
TSP from PAN+PVKI+PIN → AES under PVK → decimalize to 4 digits). Verification recomputes it
from the recovered PIN. No clear PIN or key is ever stored with the account.

## Honest scope

- **AES is real** (FIPS-197 KAT passes). The **keys** are the only toy part — clearly
  labeled non-secret lab keys in `hsm.cpp`.
- Simplifications, all labeled: AES (16-byte) PIN block instead of 3DES-on-8-byte or a full
  ISO format-4 PAN-mix; AES-CBC-MAC with zero padding instead of ISO 9797-1; one shared
  keystore instead of per-party HSMs provisioned by TR-31 key ceremony.
- The security *properties* are faithful: **clear PIN and keys never leave the HSM/EPP
  functions**, PIN verification is by PVV not by comparison, and messages are
  integrity-protected end to end.

## Where it's wired

| File | Crypto role |
|------|-------------|
| `aes.cpp` | AES-128 block cipher (FIPS-197 verified) |
| `hsm.cpp` | key store, PIN block build/translate/verify, PVV, MAC, KCV |
| `atm_host_client.cpp` | EPP: builds + TPK-encrypts the PIN block |
| `acquirer_switch.cpp` | HSM translate TPK→ZPK; MAC sign requests / verify responses |
| `issuer.cpp` | MAC verify/sign; HSM PVV PIN verification; per-card PVV at seed |

Run `make && ./issuer 9100 &  ./acquirer_switch 9000 &` then
`./atm_host_client 8000 4000000000000000 ATM00001 1234` (approve) or `... 9999` (→55).


---

[📡 free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
