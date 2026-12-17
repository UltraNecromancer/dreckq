# Lab A — CEN/XFS 3.x simulator (working)

A portable, clean-room model of the classic WOSA/XFS 3.x stack: the **Manager**
(msxfs.dll role), **registry-based Service Provider discovery** (each SP a **loadable DLL**
the Manager `dlopen`s), the **WFM memory model**, the **async + event model** (see
`ASYNC_EVENTS.md`), and **all eight** device Service Providers — each a protocol translator
talking a framed bus to a device **firmware** (see `FIRMWARE.md`). An ATM app drives them
using the real WFS API. Compiles on Linux (g++/clang++) and Windows (MinGW/MSVC).

Built from the public CEN/XFS spec. No vendor binaries, no hardware, no cash, no keys.

## Build & run

```bash
make run              # builds ./atm_demo and runs a withdrawal
./atm_demo 120        # withdraw a specific amount
./atm_demo 65         # refused: not a multiple of 10
```

MSVC: `cl /EHsc /I include apps\atm_demo.cpp src\*.cpp /Fe:atm_demo.exe`

## Files (read in this order)

| File | What it teaches |
|------|-----------------|
| `include/xfsapi.h` | The core WFS API: handles, `WFSRESULT`, error codes, `WFSStartUp/Open/GetInfo/Execute`, and the `WFM*` memory allocator. |
| `include/xfs_cdm.h` / `xfs_idc.h` / `xfs_pin.h` | Per-device-class command codes and payload structs (mirrors real `cdm.h`/`idc.h`/`pin.h`). |
| `include/spi.h` | The internal Service-Provider interface — the Manager↔SP side apps never see. |
| `xfs_registry.ini` | The "registry": logical name → provider class. Stands in for `HKLM\SOFTWARE\XFS`. |
| `src/xfsmanager.cpp` | **The Manager.** Registry load, handle table, routing, and the WFM memory chain. |
| `src/sp_cdm.cpp` | The cash-dispenser SP: cassettes, note-mix planning, DISPENSE/PRESENT, cash-unit info. |
| `src/sp_idc.cpp` / `sp_pin.cpp` | Card reader (fake test track) and PIN keypad (digit-count / opaque PIN block only). |
| `src/sp_factory.cpp` | Class tag → concrete SP (the "LoadLibrary the SP DLL" step, simplified). |
| `apps/atm_demo.cpp` | **The payoff:** an ATM app written in real WFS API style. |

## The five things this lab makes concrete

1. **The Manager is a router.** `WFSExecute(hCash, WFS_CMD_CDM_DISPENSE, …)` doesn't
   dispense anything itself — it looks up the SP behind `hCash` and forwards. Trace one
   call from `atm_demo.cpp` → `xfsmanager.cpp` → `sp_cdm.cpp` and you've understood the
   whole architecture.
2. **Registry indirection.** The app names `"CurrencyDispenser1"`, never a DLL. The
   Manager resolves that via the registry (`xfs_registry.ini` here) to a provider. Edit
   the INI, rerun — the wiring changes with no app change. That decoupling is the point of
   XFS. (Real keys are documented at the top of the INI.)
3. **The WFM memory model.** SPs build results with `WFMAllocateBuffer` (root) +
   `WFMAllocateMore` (children linked to the root); the app frees the whole graph with one
   `WFSFreeResult`. See `infoCashUnits()` allocate an array linked to the result. Verified
   leak-free and double-free-free under ASan/LSan/UBSan.
4. **Info vs Execute.** `WFSGetInfo` = read state (status, capabilities, cash units).
   `WFSExecute` = do something (dispense, present, read card). Two different verbs with two
   different category/command number spaces — exactly as in the real API.
5. **PIN never leaves the module.** `WFS_CMD_PIN_GET_PIN` returns a *digit count*;
   `GET_PINBLOCK` returns *opaque ciphertext*. There is no clear-PIN field anywhere in the
   simulator — mirroring how a real EPP protects the PIN. This is the single most
   important security property of the whole stack, made visible.

## How this maps to a real XFS 3.x system

| This lab | Real system |
|----------|-------------|
| `xfsmanager.cpp` | `msxfs.dll` (the XFS Manager) |
| `xfs_registry.ini` | `HKLM\SOFTWARE\XFS\LOGICAL_SERVICES` + `\SERVICE_PROVIDERS` |
| `CreateServiceProvider()` | Manager `LoadLibrary`-ing the SP DLL named in the registry |
| `ServiceProvider::execute()` | the SP's `WFPExecute` entry point |
| synchronous `WFSExecute` here | real `WFSExecute` (sync) **or** `WFSAsyncExecute` + completion window message |

**What's simplified (on purpose):** the async command model (real XFS posts a completion
Windows message / calls back; we return synchronously), full struct richness, event
subscription (`WFSRegister`), and the SPI version negotiation. The *shapes and flow* are
faithful; those are add-ons, not different concepts.

## Windows setup, the registry, and config files

The lab runs on Linux (INI-based service registry) **and** on Windows (the real registry,
like a production ATM):

- **`setup/xfs_registry.reg`** — the faithful two-level XFS layout:
  `LOGICAL_SERVICES\<name>` → `provider` → `SERVICE_PROVIDERS\<provider>` → `class` +
  `dllname`. This is exactly how the real XFS Manager discovers Service Providers.
- **`setup/install_windows.ps1`** — imports the registry keys (needs Admin) and builds.
- On Windows, `xfsmanager.cpp` reads those keys via `RegOpenKeyEx`/`RegEnumKeyEx`
  (`#ifdef _WIN32`); on Linux it reads `xfs_registry.ini`. Same logical-name → class map,
  two faithful sources.
- **`CMakeLists.txt`** — one build for both platforms:
  `cmake -S . -B build && cmake --build build` → `atm_demo` + the `xfs3x` shared lib.
- **`conf/xfs_devices.conf`** — externalized device configuration (cassette denominations
  & counts, initial SIU sensor states, security instrumentation). Loaded at runtime by the
  SPs — change it and rerun, no rebuild.

## Devices simulated

| Class | Provider | Models |
|-------|----------|--------|
| **CDM** | `sp_cdm.cpp` | cash dispenser: cassettes (from conf), note-mix, dispense/present |
| **PIN** | `sp_pin.cpp` | encryptor/keypad: digit count + opaque PIN block (no clear PIN) |
| **IDC** | `sp_idc.cpp` | card reader: fake TEST track 2, eject |
| **SIU** | `sp_siu.cpp` | **sensors & indicators: cabinet/safe door, tamper, vandal, operator switch, UPS** — the physical-security layer (also gates the dispenser) |
| **CIM** | `sp_extras.cpp` | cash-in / recycler: escrow → accept/rollback deposit |
| **PTR** | `sp_extras.cpp` | receipt printer: print form + cut/present (paper-out fault) |
| **DEP** | `sp_extras.cpp` | depository: envelope entry / dispense / retract |
| **CAM** | `sp_extras.cpp` | camera: security-image capture |

All eight ship as **per-SP DLLs** (`cdm_sp`…`cam_sp`, built from `sp_dll_generic.cpp`) that
the Manager loads by registry name. Except SIU, each SP is a **translator** over a framed
bus to a device **firmware** (`*_firmware.cpp`) that can run in-process or as a separate
**`device_firmware`** process (`FIRMWARE.md`). `VDM` and a few others remain a good exercise.

## Security controls: present, configurable, audited — not removed

The dispenser only acts on an approved authorization, the PIN never leaves the module, and
every decision can be audited. Those controls are the *subject* of ATM security, so they
stay in — but they're configurable and instrumented so you can **study and detect** them.
See **`SECURITY_RESEARCH.md`** for the legitimate research this enables (detection
engineering, threat modeling, control-efficacy studies).

## Why building this beats reversing a vendor SP

Every vendor's `...XFS.dll` is one implementation of exactly this contract. Once the flow
above is second nature, a real SP binary is just "this vendor's WFPExecute, compiled" —
you already know what it must do, what it returns, and how its memory is shaped. That prior
model is what makes disassembly readable. You built the map; their binary is the territory.

---

**Two generations, side by side:** the same withdrawal flow runs over *either* this XFS 3.x
Manager or the native XFS4IoT WebSocket stack (`../xfs4iot_cpp/`). The C# GUI lets you pick
3.x vs XFS4IoT at runtime; the native `../atm_native/atm.cpp` drives the 3.x stack directly.
