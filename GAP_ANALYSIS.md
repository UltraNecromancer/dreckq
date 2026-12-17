# Gap analysis — our lab vs. a real ATM ecosystem

"Make it so real it contains all the complex relations." This maps every layer of a real
ATM + payments ecosystem against what we've built, so you can see exactly what's left.

**Legend:**  ✅ done · ⬜ buildable next (legitimate, in-scope) · ⛔ intentionally out (the boundary)

---

## Recent additions (landed since the layer tables below were first written)

These are DONE and verified — the per-layer tables further down are being brought in line:

| Subsystem | Where |
|-----------|-------|
| **SP ↔ firmware split** — every peripheral SP is a protocol translator talking a framed, CRC'd bus to a device *firmware* (owns cassettes/NVRAM/faults/self-test) | `xfs3x/FIRMWARE.md`, `*_firmware.cpp` |
| **Firmware as a separate PROCESS** (`LAB_FIRMWARE=host:port`) with in-process fallback | `xfs3x/apps/device_firmware.cpp`, `run_firmware.sh`, `start_all.bat` |
| **Per-SP DLLs** — all 8 SPs ship as loadable DLLs the Manager `dlopen`s (real one-DLL-per-SP model) | `sp_dll_generic.cpp` |
| **Fault injection + error handling → auto-reversal**; sensors gate the dispenser (tamper/safe-door) | `labstate.cpp`, `sp_cdm.cpp`, `atm.cpp` |
| **Operator / supervisor mode** — refill cassettes, clear jam, self-test/diagnostics | `OperatorForm.cs`, CDM firmware `REFILL`/`SELFTEST` |
| **EMV depth** — offline **SDA**, **issuer scripts** (72), **contactless/NFC** tap, **3DES** cipher (config-switchable, `emv.conf`) | `emv.cpp`, `des.cpp`, `sp_idc.cpp`, `issuer.cpp` |
| **Cardless** QR/OTP pre-stage + redeem (single-use) | `issuer.cpp`, `acquirer_switch.cpp`, `atm_host_client.cpp` |
| **Electronic journal + receipts**, **mini-statement**, **async host auth + spinner**, **idle auto-eject** | `Journal.cs`, `MainForm.cs` |
| **Detection engine** over the audit log (PIN-guessing, MAC fail, STIP, large withdrawals) | `monitoring/audit_monitor.cpp`, `Detection.cs` |

---

## Layer 1 — XFS device classes (the peripherals)

| Device | Status | Notes |
|--------|:--:|------|
| CDM (cash dispenser) | ✅ | cassettes, note-mix, dispense/present |
| PIN / EPP (encryptor) | ✅ | ISO 9564 Format-0 block, in-module encryption boundary |
| IDC (card reader) | ✅ | magstripe TEST track, eject |
| SIU (sensors & indicators) | ✅ | doors, tamper, vandal, operator switch, UPS |
| **CIM** (cash-in / recycler) | ✅ | escrow → accept/rollback deposit (`sp_extras.cpp`) |
| **PTR** (receipt printer) | ✅ | print form + cut/present (`sp_extras.cpp`) |
| **DEP** (depository) | ✅ | envelope/cheque entry, dispense, retract (`sp_extras.cpp`) |
| **CAM** (camera) | ✅ | security image capture (`sp_extras.cpp`) |
| **IDC chip/contactless** | ✅ | EMV contact crypto (`EMV_CHIP.md`) + contactless/NFC tap read (`WFS_CMD_IDC_READ_CONTACTLESS`) |
| **TTU / BCR / VDM** | ⬜ | operator text terminal, barcode, vendor-dependent mode |

## Layer 2 — XFS mechanics   ✅ PHASE 3 DONE

| Mechanism | Status | Notes |
|-----------|:--:|------|
| Synchronous `WFSExecute` | ✅ | works today |
| **Async model** (`WFSAsyncExecute` + completion) | ✅ | worker thread → `WFS_EXECUTE_COMPLETE` message (`ASYNC_EVENTS.md`) |
| **Event model** (`WFSRegister`) | ✅ | SERVICE/USER/EXECUTE classes; unsolicited events (ITEMSTAKEN, CASHUNITTHRESHOLD, DELAYEDDISPENSE) |
| **Locking** (`WFSLock`/`WFSUnlock`) | ✅ | exclusive-access arbitration with contention |
| Cancellation | ✅ | `WFSCancelAsyncRequest` → `WFS_ERR_CANCELED` |
| Timeouts / `WFSAsyncOpen`/`GetInfo`, SYSTEM events | ⬜ | same pattern, not yet added |

## Layer 3 — ATM application (the "real app")

| Feature | Status | Notes |
|---------|:--:|------|
| Withdrawal state machine | ✅ | card → PIN → auth → dispense → present, with reversal |
| **Other transactions** | ✅ | balance, deposit, transfer, PIN change, **mini-statement**; bill-pay still ⬜ |
| **Screen/UI flow** | ✅ | GUI state machine (contextual buttons), cancel/clear, **idle timeout/auto-eject**; FIT still ⬜ |
| **EMV chip kernel flow** | ✅ | app select → CDOL1 → ARQC → validate → ARPC → TC + **offline SDA** + **issuer scripts** (`EMV_CHIP.md`); DDA/CDA still ⬜ |
| **Cardless** | ✅ | QR/OTP pre-stage + single-use redeem (`atm_host_client stage`/`cardless`) |
| Supervisor / replenishment mode | ✅ | refill cassettes, clear jam, self-test/diagnostics (`OperatorForm.cs`); settlement close via `OP=SETTLEMENT` |

## Layer 4 — Terminal ↔ host protocol

| Item | Status | Notes |
|------|:--:|------|
| Lab terminal protocol (key=value) | ✅ | simple, non-wire-compatible, on purpose |
| **NDC / DDC faithful host emulation** | ⛔ | a real terminal-protocol host is the fake-host jackpotting primitive — **out of scope, permanently** |

## Layer 5 — Acquirer switch   ✅ PHASE 2 DONE

| Feature | Status | Notes |
|---------|:--:|------|
| ISO 8583 engine + auth routing | ✅ | 0200/0210, 0400/0410 reversal, STAN/RRN |
| **Multi-issuer BIN routing** | ✅ | longest-prefix PAN routing (`switch.conf [ROUTING]`), 2 issuers |
| **Network management** | ✅ | 0800/0810 sign-on at startup + echo test |
| **Stand-in (STIP)** | ✅ | switch authorizes up to a limit when issuer unreachable |
| **MAC on messages** | ✅ | field 64 MAC under ZAK (Phase 1) |
| **Settlement / reconciliation** | ✅ | batch totals + cutover (`OP=SETTLEMENT`) |
| **TLS-like secure link** | ✅ | AES record layer + handshake (`KEY_CEREMONY.md`); real TLS lib still ⬜ |
| Store-and-forward advice (0220 retry) | ⬜ | deeper reliability follow-up |

## Layer 6 — Issuer / core banking

| Feature | Status | Notes |
|---------|:--:|------|
| Card DB + balance + approve/decline | ✅ | 00/14/51/55/91/12 |
| **PIN verification in HSM** | ✅ | Visa PVV verified in the HSM model (`hsm::verifyPin`, `issuer.cpp`) — never in app code |
| **Card lifecycle** | ⬜ | expiry, blocked/lost/stolen, activation |
| **Limits & velocity** | ⬜ | daily withdrawal limit, count/amount velocity, fraud rules |
| Account types, holds, ledger vs available | ⬜ | checking/savings/credit, posting, statements |
| Fees, currency conversion (DCC) | ⬜ | |

## Layer 7 — Cryptography & key management (the relational backbone)   ✅ PHASE 1 DONE

| Item | Status | Notes |
|------|:--:|------|
| EPP boundary + ISO 9564 block | ✅ | clear PIN never leaves the module |
| **Real AES under lab keys** | ✅ | AES-128 from scratch, FIPS-197 verified (`aes.cpp`) |
| **HSM model** | ✅ | PIN translation (TPK→ZPK), PVV verification, MAC gen/verify, KCV (`hsm.cpp`) |
| **Key relationships** | ✅ | TPK / ZPK / ZAK / PVK with KCVs — see `switch_sim/CRYPTO_HSM.md` |
| ARQC (EMV cryptogram) verify | ✅ | done in the EMV flow (`EMV_CHIP.md`) |
| **Key ceremony / TR-31 / RKL** | ✅ | TR-31 wrap/unwrap, remote key loading (`KEY_CEREMONY.md`); RSA transport still ⬜ |

## Layer 8 — Terminal management / operations

| Item | Status | Notes |
|------|:--:|------|
| **TMS / remote monitoring** | ⬜ | status, cash levels, alarms, heartbeats (SNMP-style) |
| **Config / software distribution** | ⬜ | push config + SP updates to the fleet |
| **Electronic journal** | ✅ | terminal EJ of every transaction + printed slips (`Journal.cs`); host EJ upload still ⬜ |
| Predictive cash management | ⬜ | forecast cassette depletion |

## Layer 9 — Security & monitoring (defensive — high value)

| Item | Status | Notes |
|------|:--:|------|
| Per-decision audit hooks | ✅ | conf `[SECURITY]`, SIU sensor states |
| **Detection engine** | ✅ | rules over the audit log: PIN-guessing, MAC-failure, STIP exposure, large withdrawals (`audit_monitor.cpp`, `Detection.cs`); dispense-without-auth / amount-mismatch still ⬜ |
| **Physical-event correlation** | ~ | SIU tamper/door **gate the dispenser** (interlock); door-open-*during*-dispense alerting still ⬜ |
| **Hardening model** | ⬜ | app whitelisting, XFS command authorization layer (the control real XFS lacks) |

## Layer 10 — Infrastructure / deployment realism   ✅ PHASE 4 DONE

| Item | Status | Notes |
|------|:--:|------|
| Single ATM, in-process | ✅ | |
| **Fleet of ATMs** | ✅ | `run_fleet.sh` fires many terminals concurrently |
| **Concurrency** | ✅ | thread-per-connection switch, mutex-guarded shared state |
| **Persistence & recovery** | ✅ | issuer DB+journal to disk; **reversal-on-startup** of in-doubt txns |
| **Orchestration** | ✅ | `docker-compose.yml` boots two issuers + switch on an isolated network |
| Observability + detection | ✅ | `audit.log` + `monitoring/audit_monitor` (C++) dashboard & alerts + `Detection.cs` |

---

## What to borrow from the prior art (and what to leave)

- **From KAL XFS4IoT SP-Dev:** the interface/command **schema structure** and the clean
  **async command + event** shape. Borrow the *model*, write our own minimal version.
- **From jPOS:** the **packager / field-definition** approach (declarative field tables),
  the **channel/MUX** idea (one persistent link, many in-flight requests matched by STAN),
  and the **transaction-manager / participant** pattern for the switch pipeline. Great
  design inspiration; we implement a small clean-room equivalent.
- **From HSM simulators (e.g. jPOS/py-hsm style):** the **command interface** for PIN
  translation / verification / MAC — we model the API and keep keys non-secret + labeled.
- **Leave:** anything vendor-binary-specific or terminal-protocol-faithful (NDC/DDC).

## The boundary (unchanged)

Three things stay out, by design — they're what turn a lab into attack tooling against
real machines:

1. **NDC/DDC faithful host/switch emulation** — the fake-host jackpotting primitive.
2. **Removing the security controls** — we keep them present, configurable, and audited.
3. **Reverse-engineering vendor binaries** — we build clean-room from the public specs.

Everything in the ⬜ list above is fully in-scope and makes the lab *more* realistic
without crossing any of those.

---

## Recommended build order (biggest realism per unit of work)

1. **Crypto + HSM + MAC** (Layer 7 + parts of 5/6) — the *relational backbone*: a shared
   HSM trust anchor, terminal/zone/issuer key relationships, real PIN-block encryption,
   MAC'd ISO 8583, and HSM-side PIN verification. This is what makes the components
   *mutually authenticated* instead of just talking.
2. **Switch realism** (Layer 5) — multi-issuer BIN routing, network management (0800/0810),
   STIP, settlement. Turns one link into a *network*.
3. **XFS async + event model** (Layer 2) — `WFSRegister`, unsolicited events, locking.
   Makes the device layer behave like real XFS.
4. **Ecosystem orchestration** (Layer 10) — docker-compose fleet + persistence + a
   detection dashboard (Layer 9). Makes it *run* like a deployment.
5. **EMV chip flow** (Layer 3) — the deepest single feature; ARQC/ARPC, the real card auth.
