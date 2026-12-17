# Running the lab on Windows (DLLs + EXEs, no Python)

The whole lab is C++ now and builds into native Windows binaries with one command.

## Prerequisites
- **CMake** (cmake.org) on PATH.
- A C++ toolchain: **Visual Studio Build Tools** (MSVC) — the "Desktop development
  with C++" workload — or **MinGW-w64**.

## Build
From a *x64 Native Tools Command Prompt for VS* (or any shell with cmake + compiler):
```bat
build_windows.bat
```
That runs `cmake -S . -B build` + `cmake --build build --config Release`. Everything lands
in `build\Release\`:

| Artifact | What it is |
|----------|------------|
| **xfs3x.dll** | the XFS 3.x **Manager** (registry discovery, WFM memory, async/events), exports the `WFS*`/`WFM*` API |
| **cdm_sp.dll … cam_sp.dll** (8) | the per-device **Service Provider DLLs** the Manager `LoadLibrary`s (CDM/PIN/IDC/SIU/CIM/PTR/DEP/CAM) |
| **labcrypto.dll** | crypto C ABI the C# GUI P/Invokes (PIN blocks, EMV ARQC) |
| **device_firmware.exe** | the device **firmware controller** process (`LAB_FIRMWARE` mode) |
| **device_console.exe** | interactive device test harness (fire each device/sensor, inject faults) |
| **atm.exe** | the native ATM application — drives the device DLLs **and** the host |
| **issuer.exe** | card issuer / authorization host (ISO 8583, HSM, persistence) |
| **acquirer_switch.exe** | the acquirer switch (routing, MAC, STIP, settlement) |
| **atm_host_client.exe** | a scriptable terminal (withdraw/balance/deposit/transfer/emv/stage/cardless/settlement) |
| **atm_demo / async_demo / devices_demo / emv_demo / keyceremony_demo** | XFS device, async/event, extra-device, EMV and key-ceremony demos |
| **xfs4iot_server.exe / xfs4iot_client.exe** | the XFS4IoT (WebSocket/JSON) stack |
| **audit_monitor.exe** | the detection dashboard over `audit.log` |

## Run the ecosystem
Open a few windows (or use `start`):
```bat
start build\Release\issuer.exe 9100 A
start build\Release\issuer.exe 9200 B
start build\Release\acquirer_switch.exe 9000

build\Release\atm.exe 80  4000000000000000 1234 ATM-01     :: BANK-A, approved
build\Release\atm.exe 200 5100000000000000 1234 ATM-02     :: BANK-B, routed to issuer-b
build\Release\atm.exe 50  4000000000000000 9999 ATM-03     :: wrong PIN -> declined 55

build\Release\audit_monitor.exe build\Release\audit.log    :: alerts + dashboard
```

## The XFS registry (optional, for full fidelity)
By default the Manager reads `xfs_registry.ini` (copied next to the binaries). To use the
**real Windows registry** exactly like a production ATM, run an elevated prompt:
```bat
cd xfs3x\setup
powershell -ExecutionPolicy Bypass -File install_windows.ps1
:: or just: reg import xfs_registry.reg
```
Then `atm.exe` discovers its services from `HKLM\SOFTWARE\XFS\...` (see
`xfs3x/README.md` → "Windows setup, the registry, and config files").

## Notes
- **Loopback-only by default** — the binaries bind to `127.0.0.1`. (The docker path sets
  `WFS_BIND=0.0.0.0` only inside its isolated network.)
- **Config**: cassettes/denominations/thresholds live in `conf\xfs_devices.conf`; switch
  routing/STIP in `switch.conf` — both copied next to the binaries at build time.
- Same source builds on Linux (`cmake -S . -B build && cmake --build build`) — the CI you
  already saw pass here.


---

[📡 free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
