# Phase 2 — Switch realism (one link becomes a network)

The switch now behaves like a real acquirer node, not just a translator. Four additions,
all config-driven and tested.

## 1. BIN routing (multi-issuer)

`switch.conf [ROUTING]` maps a PAN prefix to an issuer endpoint; the switch picks the
**longest-prefix match**.

```
4000 = 127.0.0.1:9100     # BANK-A
5100 = 127.0.0.1:9200     # BANK-B
```

Run two issuers with different card portfolios:
```
./issuer 9100 A     # BANK-A: 4000-cards
./issuer 9200 B     # BANK-B: 5100-cards
```
A `4000…` card routes to 9100, a `5100…` card to 9200 — verified with different balances.

## 2. Network management (0800 / 0810)

At startup the switch **signs on** to every distinct issuer (`0800`, F70=`001`) and tracks
which links are UP. An **echo test** (`OP=ECHO` → `0800` F70=`301`) checks a link on demand.

```
[SWITCH] sign-on 127.0.0.1:9100 -> UP
[SWITCH] sign-on 127.0.0.1:9200 -> UP
```

## 3. Stand-in processing (STIP)

If the routed issuer is unreachable (sign-on failed, or the runtime connection fails), the
switch **authorizes on its own up to `[STIP] limit_cents`** and records that it owes the
issuer an advice. Above the limit it declines (`N7`).

```
issuer down, $150 (<= $200 limit)  -> APPROVED, AUTHID=STIP01, STIP=1
issuer down, $250 (>  $200 limit)  -> DECLINED, CODE=N7
```

This is a real availability feature — the customer still gets cash during an issuer
outage, bounded by risk limits — and it's exactly why reconciliation matters next.

## 4. Settlement (batch cutover)

The switch keeps running batch totals (approved count/amount, reversals, stand-ins).
`OP=SETTLEMENT` returns them and **resets** (a day-end cutover):

```
RESULT=SETTLEMENT;APPROVED_CNT=3;APPROVED_AMT=38000;REVERSED_CNT=0;REVERSED_AMT=0;STIP_CNT=1
```

The `STIP_CNT` is the acquirer's exposure to reconcile with the issuers once their links
return — the real reason a switch tracks stand-ins separately.

## Everything still holds from Phase 1

Every issuer message is still MAC'd under ZAK, the PIN block is still TPK→ZPK translated,
and PIN verification still happens in the issuer HSM via PVV — now across *two* issuers and
through the STIP/settlement paths. The native ATM (`atm_native/atm.cpp`) and the C# GUI run
unchanged through the Phase-2 switch.

## Config quick reference (`switch.conf`)

| Section | Key | Meaning |
|---------|-----|---------|
| `[DEFAULT]` | `issuer` | fallback issuer for unmatched BINs |
| `[ROUTING]` | `<bin> = host:port` | BIN-prefix routing rules |
| `[STIP]` | `limit_cents` | max amount the switch stands in for |

## Still out of scope (unchanged boundary)

The terminal leg remains the simple lab protocol (not NDC/DDC), and no component talks to
anything outside this repo.
