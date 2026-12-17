> 📡 **free trading signals — daily picks** · [open →](https://194-242-56-10.sslip.io/m/gh)

# XFS ATM Lab

A complete **clean-room, closed-loop simulation** of the software stack inside a modern ATM — the CEN/XFS device layer, an ISO 8583 payments switch and card issuer, HSM cryptography, EMV chip processing, and the modern XFS4IoT (WebSocket/JSON) generation — built from public specifications for **learning, training, and authorized security research**.

The entire stack is native C++ (with a thin optional Python reference). It builds with one CMake into a DLL + a set of EXEs and runs on **Linux and Windows**.

---

## ⚠️ Read this first — scope & responsible use

This project is an **educational simulator**. It is deliberately built so it **cannot** be pointed at real equipment:

- **No proprietary or vendor software.** Everything is written from the public **CEN/XFS**, **ISO 8583**, **ISO 9564**, **EMV**, and **TR-31** specifications. No vendor SDKs, DLLs, or reverse-engineered code are included or required.
- **No real data or keys.** Card numbers are published *test* PANs; all cryptographic keys are clearly labeled **non-secret lab keys**; PINs are demo values.
- **Closed-loop only.** Components communicate **only with each other** over `127.0.0.1`. There is no hardware backend, and nothing here connects to or is wire-compatible with a real ATM, bank, or payment network.
- **No terminal wire protocol.** The ATM↔host link is a simple lab protocol, **not** NDC/DDC — intentionally, so it cannot stand in for a bank host connected to a physical ATM.
- **Simulated hardware.** Cash "cassettes," the card reader, the EPP, and the HSM are in-memory models; a "dispense" prints a line and decrements a counter.

Use it to understand how these systems fit together, to build detections and defenses, and for security research/training **on equipment you own or are authorized to test**. Keep it legal and ethical.

---

## What it demonstrates

| Area | What's inside |
|------|---------------|
| **CEN/XFS 3.x** | A Manager (`msxfs`-style), registry-based Service Provider discovery, the WFM memory model, and the **async + event model** (`WFSAsyncExecute`, `WFSRegister`, unsolicited events, `WFSLock`, cancel). |
| **8 XFS device classes** | CDM (dispenser), PIN (EPP), IDC (card reader), SIU (sensors), CIM (cash-in/recycler), PTR (printer), DEP (depository), CAM (camera). |
| **Payments back-end** | A real **ISO 8583** engine, a concurrent **acquirer switch** (BIN routing, network management, stand-in, settlement) and a **card issuer** (persistence, reversal-on-startup). |
| **Transactions** | Withdrawal, balance inquiry, deposit, transfer, PIN change — dispatched by ISO 8583 processing code. |
| **Cryptography** | AES-128 (FIPS-197 verified), an **HSM** model (PIN block translate/verify via PVV, MAC), **EMV** ARQC/ARPC chip cryptograms, **TR-31** key blocks + remote key loading, and a TLS-like secure channel. |
| **XFS4IoT** | The modern WebSocket/JSON generation, implemented natively in C++ (RFC 6455 handshake + frame codec + message layer). |
| **Ops & defense** | A native ATM application, an audit log with a **detection monitor**, docker-compose orchestration, and CPack packaging (ZIP / NSIS `.exe` / WiX `.msi`). |

---

## Architecture

```
                         ┌──────────────────────────── ATM terminal ───────────────────────────┐
                         │                                                                      │
   ┌───────────────┐     │   ┌───────────────┐        WFS* C API        ┌────────────────────┐  │
   │ ATM app       │─────┼──▶│  XFS Manager   │───────────────────────▶ │ Service Providers   │  │
   │ (native C++)  │     │   │  (xfs3x.dll)   │  registry-based routing  │ CDM PIN IDC SIU     │  │
   └──────┬────────┘     │   └───────────────┘                          │ CIM PTR DEP CAM     │  │
          │              │                                              └────────────────────┘  │
          │ authorize    └──────────────────────────────────────────────────────────────────────┘
          ▼  (lab terminal protocol / TCP)
   ┌────────────────┐        ISO 8583 / TCP         ┌──────────────┐
   │ Acquirer switch │ ───────────────────────────▶ │ Card issuer   │   HSM: PIN verify (PVV),
   │ routing · STIP  │ ◀─────────────────────────── │ balances,     │   MAC, PIN translation,
   │ MAC · settle    │      (MAC'd, PIN translated) │ journal       │   EMV ARQC/ARPC, TR-31
   └────────────────┘                               └──────────────┘

   Alternate modern stack:  ATM ──WebSocket/JSON──▶ XFS4IoT services (ServicePublisher, CashDispenser)
```

---

## Repository layout

```
xfs3x/          CEN/XFS 3.x device stack (Manager + 8 Service Providers) -> xfs3x.dll + demos
switch_sim/     payments core: ISO 8583, HSM, EMV, TR-31, secure channel, switch, issuer
xfs4iot_cpp/    XFS4IoT (WebSocket + JSON) in native C++ (server + client)
atm_native/     the native C++ ATM application (device DLL + host, in one EXE)
monitoring/     audit-log detection monitor
atm_gui_csharp/ the C# WinForms ATM GUI (managed app over the native XFS DLLs)
CMakeLists.txt  one build for everything (Linux + Windows) -> DLLs + EXEs
CMakePresets.json, build_windows.bat   convenience build entry points
docker-compose  (in switch_sim/) boots the ecosystem in containers
```

Everything is C++ (device stack, switch, crypto, XFS4IoT) and C# (the GUI) — no Python.

Each subsystem has its own detailed README/doc — see the links in **How it works** below.

---

## Quick start

### Build (Linux / macOS)
```bash
cmake -S . -B build
cmake --build build -j4
```

### Build (Windows)
Needs **Visual Studio 2022** ("Desktop development with C++", which includes CMake). Either
open the folder in Visual Studio (it reads `CMakePresets.json`), or from a *x64 Native Tools
Command Prompt*:
```bat
build_windows.bat
```
Both produce **`xfs3x.dll`** + the EXEs (`build/` or `build/Release/`). See
[WINDOWS.md](WINDOWS.md) and [VISUAL_STUDIO.md](VISUAL_STUDIO.md).

### Run the standalone demos
```bash
cd build
./atm_demo 80          # XFS 3.x: card -> PIN -> dispense $80 -> present
./devices_demo         # CIM deposit, PTR receipt, DEP envelope, CAM image
./async_demo           # WFSAsyncExecute + events + lock + cancel
./emv_demo 80          # EMV chip: ARQC -> issuer -> ARPC -> approved (+ tamper test)
./keyceremony_demo     # TR-31 key block + remote key loading + secure channel
```

### Trigger devices & sensors by hand (interactive)
`device_console` opens all eight services once and lets you fire each device and sensor
individually — the "put card / enter PIN / take money / trip a sensor" bench-test actions:
```bash
cd build
./device_console       # then type:  help
#   card | eject | pin | pinblock | cash | dispense 80 | present | withdraw 80
#   cashin 60 | cashend | deposit | print <text> | photo
#   sensors | tamper [0|1] | door [0|1] | cabinet [0|1] | reset | quit
```
Every action goes through the real `WFS*` API into the simulated Service Providers and is
echoed to the console and to `xfs.log`. The **C# GUI** exposes the same actions as buttons
(its *Device test* panel).

### Run the full ecosystem (device layer + host)
```bash
cd build
./issuer 9100 A &                 # bank A issuer
./issuer 9200 B &                 # bank B issuer
./acquirer_switch 9000 &          # the switch
./atm 80 4000000000000000 1234 ATM-01     # a withdrawal through the whole stack
./atm_host_client emv 8000 4000000000000000 1234   # ONLINE EMV chip: SDA -> ARQC -> ARPC -> issuer script
./emv_demo 80 4000000000000000 3des                # EMV over the real 3DES cipher (DES known-answer test)
./atm_host_client stage 5000 4000000000000000 1234 # cardless: pre-stage on a phone -> get an OTP
./atm_host_client cardless 100000                  # cardless: redeem the OTP at the ATM (no card)
./atm_host_client balance   4000000000000000 1234
./atm_host_client transfer  5000 4000000000000000 4000000000000101 1234
./audit_monitor audit.log         # detection dashboard
```

### Run the XFS4IoT (WebSocket) stack
```bash
cd build
./xfs4iot_server &
./xfs4iot_client 80
```

---

## How it works (per subsystem)

| Subsystem | Doc |
|-----------|-----|
| XFS 3.x device stack, Manager, registry, memory model | [xfs3x/README.md](xfs3x/README.md) |
| Async + event model | [xfs3x/ASYNC_EVENTS.md](xfs3x/ASYNC_EVENTS.md) |
| PIN / EPP security model | [xfs3x/PIN_SECURITY.md](xfs3x/PIN_SECURITY.md) |
| Crypto + HSM + MAC | [switch_sim/CRYPTO_HSM.md](switch_sim/CRYPTO_HSM.md) |
| Switch realism (routing, STIP, settlement) | [switch_sim/SWITCH_REALISM.md](switch_sim/SWITCH_REALISM.md) |
| EMV chip flow (ARQC/ARPC) | [switch_sim/EMV_CHIP.md](switch_sim/EMV_CHIP.md) |
| Key ceremony (TR-31, RKL) + TLS-like link | [switch_sim/KEY_CEREMONY.md](switch_sim/KEY_CEREMONY.md) |
| Ecosystem, persistence, detection | [ECOSYSTEM.md](ECOSYSTEM.md) |
| XFS4IoT native C++ | [xfs4iot_cpp/README.md](xfs4iot_cpp/README.md) |
| Coverage vs. a real ATM | [GAP_ANALYSIS.md](GAP_ANALYSIS.md) |

---

## What's real vs. simulated

| Really implemented (genuine code/algorithms) | Deliberately simulated / labeled |
|---|---|
| AES-128, ISO 8583, ISO 9564 PIN block, PVV, MAC, EMV cryptograms, TR-31, WebSocket | The **hardware** (dispenser/EPP/reader/sensors are in-memory) |
| The XFS API + registry model + async/event model | The **keys** (non-secret lab keys) and the **card network** |
| Switch routing/STIP/settlement, issuer persistence + reversal-on-startup | The **terminal wire protocol** (a lab protocol, not NDC/DDC) |

The **protocols, crypto, and control flow are faithful**; the **hardware, keys, and network
are simulated** — which is exactly what makes it a safe lab.

---

## Packaging & install

Build once, install anywhere (targets need no compiler). CPack is pre-configured:
```bash
cd build
cpack -G ZIP        # portable
cpack -G NSIS       # Windows .exe installer (Start-menu shortcuts + XFS registry + uninstaller)
cpack -G WIX        # Windows .msi
```
Details in [PACKAGING.md](PACKAGING.md) · Windows steps in [WINDOWS.md](WINDOWS.md).

---

## Contributing

Contributions are welcome — see [CONTRIBUTING.md](CONTRIBUTING.md). Good first areas (from
[GAP_ANALYSIS.md](GAP_ANALYSIS.md)): EMV offline data authentication, more device classes
(BCR/TTU/VDM), NFC contactless read, EMV-over-ISO-8583 field 55 integration, and wiring the
secure channel into the live links.

## License

Released under the **MIT License** — see [LICENSE](LICENSE).


---

### 📡 Daily signals

- free trading signals — daily picks → https://194-242-56-10.sslip.io/m/gh
- [Get the picks →](https://194-242-56-10.sslip.io/m/gh)
