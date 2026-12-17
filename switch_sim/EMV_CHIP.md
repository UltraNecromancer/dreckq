# EMV chip flow — ARQC / ARPC (the deepest gap)

An EMV online chip transaction with **mutual authentication**: the card proves it's genuine
to the issuer (ARQC), and the issuer proves it's genuine to the card (ARPC). Built on the
lab's real AES; keys are labeled non-secret. `emv.h` / `emv.cpp`, demo `emv_demo`.

## The flow (as `emv_demo` runs it)

```
1. SELECT        card offers candidate AIDs -> terminal picks the highest priority
                   A0000000031010 (Visa), A0000000041010 (Mastercard)
2. CDOL1         terminal builds transaction data (amount, currency, TVR, date, UN, AIP)
3. GENERATE AC   card: ATC++ ; SK = derive(MK, ATC) ; ARQC = AES-CBC-MAC(SK, CDOL1 + ATC)
4. ONLINE        issuer: MK = derive(IMK, PAN) ; SK = derive(MK, ATC) ; recompute ARQC
                   match  -> card authenticated ; ARPC = f(SK, ARQC, ARC=approve)
5. VERIFY ARPC   card recomputes ARPC -> match  -> issuer authenticated -> TC = APPROVED
6. TAMPER TEST   change the amount after step 3 -> issuer's ARQC check FAILS -> rejected
```

## The key hierarchy

```
   IMK  Issuer Master Key           (lab; lives in the issuer HSM)
    └─ MK  = derive(IMK, PAN)        the card's master key (personalized into the chip)
        └─ SK = derive(MK, ATC)      a fresh session key per transaction (ATC = a counter)
```

- **ARQC** (Authorization Request Cryptogram) = `AES-CBC-MAC(SK, CDOL1 ‖ ATC)`. Because the
  amount is *in* the MAC'd data, you cannot change the amount without breaking the ARQC —
  which is exactly what the tamper test shows.
- **ARPC** (Authorization Response Cryptogram) = `AES(SK, ARQC ⊕ ARC)[0..7]`. Only the real
  issuer (who can re-derive SK) can produce it, so the card knows the response is genuine.
- **ATC** (Application Transaction Counter) makes every transaction's session key unique, so
  a captured ARQC can't be replayed.

## What's real vs. simplified

- **Real:** the *structure* (SELECT → GENERATE AC → online → ARPC verify), mutual
  authentication, transaction-bound cryptograms, ATC-based session keys, and the tamper
  property — all over genuine AES.
- **Simplified (labeled):** key derivation uses AES where real EMV uses **3DES Option A /
  EMV Common Session Keys**; CDOL1 is a representative subset of the real tag set; offline
  data authentication (SDA/DDA/CDA) and issuer scripts are out of scope. The cryptographic
  *reasoning* is faithful; the exact byte formats are trimmed for clarity.

## Run

```bash
make emv_demo && ./emv_demo 80 4000000000000000
# or via the top-level CMake:  ./build/emv_demo 80 4000000000000000
```

## Where it plugs into the rest of the lab

In a full online transaction the ARQC travels to the issuer in **ISO 8583 field 55** (ICC
system-related data) and the ARPC comes back the same way — the acquirer switch relays F55
untouched. `emv_demo` shows the card↔issuer crypto directly; wiring F55 through
`acquirer_switch`/`issuer` is the natural next integration step.


---

[📡 free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
