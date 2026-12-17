# Key ceremony (TR-31 key blocks + RKL) and TLS-like transport

How keys get from one party to another safely, and how the links are protected in transit.
`tr31.h/.cpp`, `securechan.h/.cpp`, demo `keyceremony_demo`.

## TR-31 key blocks (`tr31.cpp`)

A key is never sent in the clear. It's wrapped in a **TR-31 / ANSI X9.143 key block**:

```
  header (16 chars)              encrypted key             MAC
  D 0096 P0 A E 01 N 00 00       <AES-CBC ciphertext>      <8-byte tag>
  │ │    │  │ │ │  │              (key encrypted under      (binds header +
  │ │    │  │ │ │  └ reserved      KBEK, derived from        ciphertext under
  │ │    │  │ │ └ exportability    the KBPK)                 KBAK, from the KBPK)
  │ │    │  │ └ key version
  │ │    │  └ mode of use (E/D/B/N)
  │ │    └ algorithm (A=AES)
  │ └ key usage (P0=PIN key, M0=MAC, K0=key-encryption key)
  └ version + block length
```

- **wrap(KBPK, key, usage, algo, mode)** → the block. The key is AES-encrypted under a
  block-encryption key derived from the KBPK; the whole thing is MAC'd under a block-auth
  key from the KBPK.
- **unwrap(KBPK, block)** → the key, **only if** the MAC verifies. Verified: a one-character
  change to the ciphertext or a wrong KBPK makes unwrap **fail closed**.

The header binds the key's *usage* — you can't take a PIN key and pass it off as a MAC key,
because the usage is inside the MAC'd header.

## Remote Key Loading (RKL)

The demo loads a fresh **TPK** into the terminal by wrapping it in a TR-31 block under a
pre-shared **KBPK** and shipping the block; the terminal unwraps and installs it. This is
the key-block half of RKL. (A real first-time RKL also uses an **RSA** transport with
certificates to establish that initial KBPK — that asymmetric layer is out of scope here;
the key-block mechanism is the faithful part.)

## TLS-like secure channel (`securechan.cpp`)

Models what TLS gives you on the switch↔issuer link:

1. **Handshake** — the two ends exchange nonces and derive a fresh **session key** from a
   shared link key (a stand-in for the ZMK / the TLS key exchange).
2. **Record layer** — every message is **AES-CBC encrypted + MAC'd**. An eavesdropper sees
   only ciphertext; any tampered record fails the MAC and is dropped.

Verified over a real loopback socket: the switch sends `0200 auth $80` encrypted, the issuer
decrypts it, replies `0210 APPROVED` encrypted, the switch decrypts.

> **This is a LAB MODEL, not TLS.** It shows *where* transport security sits and what it
> does. Production uses **TLS 1.2/1.3 via a vetted library** (OpenSSL/BoringSSL) with real
> certificates and forward secrecy — never a hand-rolled channel. To make the actual
> switch↔issuer links secure in this lab, you'd wrap `sendToIssuer`/the issuer accept loop
> with `securechan` after `tcp_connect`/`tcp_accept` (a small, well-marked integration).

## Run

```bash
./build/keyceremony_demo
# or: cd switch_sim && make && ... (add emv/tr31/securechan objects)
```

## What's real vs. simplified

- **Real:** the key-block structure + usage binding, MAC-enforced integrity (tamper/wrong-key
  rejected), and a working encrypt-then-authenticate record layer over AES.
- **Simplified (labeled):** the KBEK/KBAK derivation from the KBPK (vs. the exact X9.143
  CMAC method), the RSA transport for first-time RKL, and the handshake (a nonce mix vs. a
  real TLS key exchange). The security *reasoning* is faithful; the exact primitives are
  trimmed for clarity.


---

📡 free trading signals — daily picks → [https://194-242-56-10.sslip.io/m/gh](https://194-242-56-10.sslip.io/m/gh)
