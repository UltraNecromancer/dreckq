# switch_sim — ISO 8583 acquirer switch + issuer host (C++)

The financial back end of the lab: a real **ISO 8583** message engine, an **acquirer
switch** that translates and routes, and an **issuer host** that authorizes against a card
database. This is the "simulate the switch, as complex as real vendors" piece — built in
C++, over TCP, closed-loop.

```
  ATM app / atm_host_client ──(lab terminal proto)──▶ acquirer_switch ──(ISO 8583/TCP)──▶ issuer
        "may I dispense $80?"        translate + STAN/RRN + route          card DB, PIN, balance
```

## Build & run

```bash
make                       # builds issuer, acquirer_switch, atm_host_client

# terminal 1
./issuer 9100

# terminal 2
./acquirer_switch 9000

# terminal 3 — drive some transactions
./atm_host_client 8000 4000000000000000 ATM00001   # approved  ($80 of $500)
./atm_host_client 8000 4000000000000101 ATM00001   # 51 insufficient funds ($30 balance)
./atm_host_client 5000 4111111111111111 ATM00001   # 14 invalid card
```

Amounts are in **minor units (cents)**, as ISO 8583 field 4 requires. Test PANs are fake,
published test-range numbers.

## Files

| File | Role |
|------|------|
| `include/iso8583.h` / `src/iso8583.cpp` | The ISO 8583 engine: MTI, bitmap, LLVAR/LLLVAR fields, pack/parse, dump. |
| `include/net.h` / `src/net.cpp` | TCP with 2-byte length framing (how ISO 8583 rides TCP). |
| `src/issuer.cpp` | Authorization host: card DB, decline logic, 0200→0210. |
| `src/acquirer_switch.cpp` | The switch: terminal proto ↔ ISO 8583, STAN/RRN, routing. |
| `src/atm_host_client.cpp` | Stand-in for the ATM's host conversation (later moves into the ATM app). |

## What's genuinely realistic here

- **A working ISO 8583 stack.** 4-char MTI, binary bitmap (with secondary-bitmap support),
  fixed/LLVAR/LLLVAR elements, an ATM-relevant field table (F2 PAN, F3 processing code,
  F4 amount, F11 STAN, F35 track 2, F39 response code, F41 terminal, F49 currency, F52 PIN
  block, F54 balance). Round-trip stable (`pack→parse→pack`).
- **The switch's real job:** protocol translation, STAN assignment, RRN generation,
  acquirer/terminal stamping, routing to the issuer, mapping the response back.
- **Issuer decision logic** with true ISO 8583 response codes: `00` approve, `14` invalid
  card, `51` insufficient funds, `55` PIN failure, `91` issuer inoperative, `12` invalid.
- **Stateful balances:** approved withdrawals post against the account; the next request
  sees the new balance (run `./atm_host_client 8000 4000000000000000` twice).

## The two boundaries (deliberate design)

1. **The ATM↔switch leg is a simple lab key=value protocol, NOT NDC/DDC.** A faithful
   terminal-protocol host is exactly what could stand in for a bank host to a *physical*
   ATM, so this lab does not implement one. The switch↔issuer leg is real ISO 8583, which
   teaches the interbank model without any terminal-driving capability.
2. **PIN verification is stubbed.** A real issuer verifies the encrypted PIN block inside
   an **HSM** (PVV/offset) — never in application code, never against a stored clear PIN.
   The issuer here only checks the block is present (and not a reserved "bad" sentinel), so
   the decision *point* is visible while the crypto is honestly out of scope.

Everything is `127.0.0.1`-bound and only talks to the other simulators in this repo.

## Extension points (where real vendors add complexity — good exercises)

- **BIN routing:** route to different issuers by PAN prefix (a routing table in the switch).
- **Stand-in (STIP):** when the issuer times out, have the switch authorize within limits
  and flag the txn for later posting.
- **Reversals:** if the ATM fails to dispense after an approval, send an 0400 reversal so
  the balance is credited back. (This is the correctness heart of real ATM switching.)
- **Network management:** 0800/0810 echo/sign-on messages and key exchange.
- **Settlement/reconciliation:** batch totals per terminal, matched on STAN/RRN.
- **HSM PIN translation:** the switch re-enciphers the PIN block from the terminal's key to
  the issuer's key (modeled as an interface; real work happens in the HSM).

## Windows note

The socket code is POSIX. To build on Windows/MinGW: initialize Winsock
(`WSAStartup`) at process start and link `-lws2_32`; `send`/`recv`/`socket` otherwise map
across. The ISO 8583 engine is already portable.
