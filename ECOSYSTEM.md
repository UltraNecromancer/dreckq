# Phase 4 — Ecosystem orchestration (the finale)

The whole thing now runs as a small production-shaped ecosystem: concurrent switch,
persistent issuers with crash recovery, a full fleet, an audit trail, a detection monitor,
and one-command orchestration.

## What was added

### Concurrent switch
`acquirer_switch` now handles **one thread per ATM connection** (`handleConnection` on a
detached thread), so many terminals transact at once. Shared state — the STAN counter, the
batch totals, the audit log — is mutex-protected; `localtime_r` replaces the non-reentrant
`localtime`. Verified with a concurrent fleet (9 auth + 5 advices interleaved, unique STANs).

### Issuer persistence + completion advice + reversal-on-startup
The reliability heart of a host:

- Balances persist to `issuer_<bank>.db`; the in-doubt journal to `.jrnl`.
- On authorization the issuer **debits and marks the transaction IN-DOUBT**.
- The ATM sends a **completion advice (0220)** after a successful dispense → the issuer
  marks it **COMPLETED**. A **reversal (0400)** marks it **REVERSED**.
- **On restart, any transaction still IN-DOUBT is auto-reversed** — because the ATM crashed
  between auth and confirmation, so the cash was never confirmed dispensed and the money
  must go back.

Verified: a normal `$80` (auth+completion) stays debited; a crashed `$150`
(`atm_host_client … nocomplete`, auth only) is **auto-reversed on issuer restart**
(`$270 → $420`).

### Audit log + detection monitor (the defensive payoff)
The switch appends one line per transaction to `audit.log`:

```
epoch,terminal,pan4,amount_cents,result,code,stan,rrn,stip
```

`monitoring/audit_monitor` (C++) reads it and produces a dashboard + **alerts** (the C# GUI's
`Detection.cs` panel applies the same rules live):

| Alert | Trigger |
|-------|---------|
| PIN guessing (HIGH) | ≥3 wrong-PIN (55) on one card |
| MAC failure (HIGH) | any `A1` (tamper / key mismatch) |
| Card testing (MED) | ≥2 declines then an approval on one card |
| Stand-in exposure (MED) | STIP approvals (unreconciled issuer risk) |
| Velocity (MED) | many txns from one terminal in a short window |
| Large withdrawal (LOW) | approved amount over a threshold |

It correctly separates **auth attempts** from **completion/reversal advices** so advices
don't inflate the dispensed totals. This is the skill that transfers to real ATM defense:
define what normal looks like, then detect the deviations.

## Run it

**Locally** (loopback, closed-loop):
```bash
./run_ecosystem.sh                 # terminal 1: two issuers + switch
./run_fleet.sh                     # terminal 2: a concurrent fleet (incl. a PIN-guess burst)
./build/audit_monitor audit.log    # the dashboard + alerts (C++; or legacy: python3 monitoring/detect.py)
```

**In containers** (`switch_sim/docker-compose.yml`):
```bash
cd switch_sim
docker compose up --build -d
docker compose exec switch ./atm_host_client 8000  4000000000000000 ATM01 1234
docker compose exec switch ./atm_host_client 20000 5100000000000000 ATM02 1234
docker compose exec switch cat audit.log
docker compose restart issuer-a    # persistence + reversal-on-startup survive the restart
docker compose down
```
`WFS_BIND=0.0.0.0` is set **only** inside the isolated docker bridge network so containers
reach each other; the default everywhere else stays loopback-only. Issuer balances/journal
live in named volumes, so a container restart exercises persistence + reconciliation.

## Reversal-on-startup, step by step

```
1. auth $150 approved   -> issuer debits, journal RRN=x = INDOUBT, balance $270
2. (ATM "crashes": no completion advice sent)
3. issuer restarts      -> reads journal, sees RRN=x still INDOUBT
4. auto-reverse          -> credit $150 back, journal RRN=x = REVERSED, balance $420
```

No money is lost when a machine dies mid-transaction — the property real switches are
built around.

## Honest scope

- The switch uses **detached** per-connection threads (the process runs until killed; the
  OS reclaims threads). The XFS Manager (Phase 3) joins its workers because it has a clean
  shutdown; the switch is a long-running daemon.
- `depends_on` in compose orders startup but doesn't wait for readiness — so STIP is armed
  only on **real** connect failures (the startup sign-on is informational), which makes
  container start-order irrelevant.
- Persistence is plain text files (readable, debuggable); a real host uses a transactional
  DB. The *reconciliation logic* is the point, and it's faithful.


---

📡 Signals: [free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
