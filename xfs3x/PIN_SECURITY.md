# How the PIN really works — and how we simulate it

You were right: **the PIN is encrypted inside the keypad hardware, not on the PC.** The
first version of the sim glossed over that. Here's the real model and how `sp_pin.cpp`
now mirrors it.

## The real hardware: the EPP

An ATM's keypad is an **EPP — Encrypting PIN Pad** (a.k.a. PIN pad / EPP module). It's a
**PCI PTS-certified, tamper-responsive** secure module — its own processor, keypad, and
protected memory in one sealed unit. Critically:

- The customer's keystrokes go **straight into the EPP**, never onto the PC bus as digits.
- The EPP **formats and encrypts** the PIN internally.
- The EPP's keys live in **tamper-responsive memory that zeroizes on physical attack**
  (drilling, opening, temperature/voltage glitching) — so prying the module open destroys
  the keys rather than revealing them.
- What the PC (and the XFS PIN Service Provider) receives is **only the encrypted PIN
  block** — ciphertext. The clear PIN is never visible to Windows, the app, or XFS.

So in XFS terms: `WFS_CMD_PIN_GET_PIN` returns a **digit count** (the app can show `****`),
and `WFS_CMD_PIN_GET_PINBLOCK` returns an **opaque encrypted block**. There is no XFS call
that returns the clear PIN, by design.

## The PIN block (ISO 9564) — what the EPP builds

The sim now constructs a real **ISO 9564 Format-0** PIN block (see
`buildIso0ClearBlock()`), which is how most ATMs format it:

```
  PIN field :  0  L  P P P P  F F F F F F F F F F      (L = PIN length, P = PIN digit, F = pad)
  PAN field :  0 0 0 0  <12 rightmost PAN digits, excluding the check digit>
  clear block = PIN field  XOR  PAN field              (8 bytes)
```

XOR-ing the PAN in means the same PIN on two different cards produces two different
blocks — a replay/analysis defense. The clear block is then **encrypted under the PEK**
(PIN Encryption Key) to produce the block that leaves the module.

## How the code mirrors the boundary

In `sp_pin.cpp::getPinBlock()`:

- `clearPin`, `pan`, and `PEK` are **locals private to the function** — fake/test values
  that are never put in a `WFSRESULT`, never logged, and discarded when the function
  returns. That *is* the module boundary, expressed in code.
- `buildIso0ClearBlock()` + `eppEncrypt()` run "inside the EPP."
- Only the **ciphertext** is copied into `WFSPINBLOCK.lpbPinBlock` and returned.

> `eppEncrypt()` is a keyed transform, **not** real 3DES/AES — deliberately. The lesson is
> the *boundary and the block format*, not the cipher. A real EPP uses 3DES or AES under a
> key you cannot extract; simulating strong crypto with a key sitting in the source would
> teach the opposite of the real security property.

## The key hierarchy (why you can't just "decrypt the block")

The PEK isn't a lone secret. Keys form a hierarchy, each encrypted under the one above,
rooted in hardware:

```
  LMK  (Local Master Key, lives only in the issuer/acquirer HSM)
   └─ ZMK (Zone Master Key, shared acquirer<->issuer, exchanged by key ceremony)
       └─ ZPK / PEK (working PIN keys, rotated; used to encrypt PIN blocks on the wire)
```

Nobody along the path ever holds a key *and* a clear PIN together in software. That's the
whole design.

## PIN translation at the switch (the part people miss)

The terminal encrypts the PIN under **its** key. The issuer expects it under a **different**
key. So the acquirer **switch doesn't decrypt-then-reencrypt in software** — it asks its
**HSM to translate** the block: decrypt under the terminal key and re-encrypt under the
zone/issuer key, **entirely inside the HSM**, clear PIN never exposed. In our lab this is
a noted extension point on the switch (`switch_sim/README.md` → "HSM PIN translation");
we model the message flow and leave the crypto as an HSM interface, honestly out of scope.

## What this means for security research (the honest version)

- **Do** study: the block format, the boundary, where each key lives, what an audit trail
  of a PIN entry looks like, how to detect an EPP reporting `tamper`. All legitimate and in
  this lab.
- **Don't** expect: a way to recover a clear PIN from a block, or to extract EPP/HSM keys.
  Those protections are the point of the hardware; attacking real ones is exactly the line
  this project stays on the right side of. (Known HSM-API and EPP attacks exist in the
  literature and are handled through vendor disclosure — not tooling against live units.)


---

📡 free trading signals — daily picks → [https://194-242-56-10.sslip.io/m/gh](https://194-242-56-10.sslip.io/m/gh)
