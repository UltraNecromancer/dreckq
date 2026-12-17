# Running the XFS 3.x lab on a Windows VM — step by step

The XFS 3.x device stack builds into **xfs3x.dll** + several EXEs and runs natively on
Windows. These steps assume a clean Windows 10/11 VM.

> Note: the Windows-specific code (registry read, Winsock, DLL exports) was written to be
> correct but built/tested on Linux here — expect at most minor MSVC fix-ups on the VM.

## 1. Install the toolchain (once)
Install either path:
- **MSVC (recommended):** "Build Tools for Visual Studio" → check **Desktop development with
  C++**. This gives `cl.exe` + `cmake`.
- **or MinGW-w64** (gcc) + standalone **CMake** (cmake.org), both on `PATH`.

Verify in a terminal:
```bat
cmake --version
cl            ::  (MSVC)   — or:   g++ --version   (MinGW)
```

## 2. Copy the lab onto the VM
Copy the whole `XFS_Lab` folder to the VM, e.g. `C:\XFS_Lab`.

## 3. Build (one command)
Open **"x64 Native Tools Command Prompt for VS"** (MSVC) or any shell with cmake+compiler:
```bat
cd C:\XFS_Lab
build_windows.bat
```
That runs `cmake -S . -B build` + `cmake --build build --config Release`. Output lands in
**`C:\XFS_Lab\build\Release\`** (MSVC) or `C:\XFS_Lab\build\` (MinGW/Ninja):
`xfs3x.dll`, `atm_demo.exe`, `async_demo.exe`, `devices_demo.exe`, `atm.exe`,
`issuer.exe`, `acquirer_switch.exe`, `atm_host_client.exe`, `audit_monitor.exe`.

The build copies `xfs_registry.ini`, `conf\xfs_devices.conf`, and `switch.conf` next to the
binaries automatically.

## 4a. Run the XFS 3.x device demos (standalone — no host needed)
From the binary directory (so it finds `xfs3x.dll`, the registry INI, and `conf\`):
```bat
cd C:\XFS_Lab\build\Release
atm_demo.exe 80        :: card -> PIN -> dispense $80 -> present (pure XFS device flow)
async_demo.exe         :: WFSAsyncExecute + WFSRegister events + lock + cancel
devices_demo.exe       :: CIM deposit, PTR receipt, DEP envelope, CAM image
```

## 4b. Run a full withdrawal through the host (device layer + switch)
Open three prompts, all `cd C:\XFS_Lab\build\Release` first:
```bat
:: prompt 1
issuer.exe 9100 A
:: prompt 2
acquirer_switch.exe 9000
:: prompt 3
atm.exe 80 4000000000000000 1234 ATM-01     :: approved
atm.exe 50 4000000000000000 9999 ATM-03     :: wrong PIN -> declined 55
audit_monitor.exe audit.log                 :: alerts + dashboard
```

## 5. (Optional) Use the REAL Windows registry instead of the INI
To have the Manager discover its Service Providers from `HKLM\SOFTWARE\XFS\...` exactly like
a production ATM, open an **elevated** prompt (Run as Administrator):
```bat
cd C:\XFS_Lab\xfs3x\setup
reg import xfs_registry.reg
:: or:  powershell -ExecutionPolicy Bypass -File install_windows.ps1
```
Then `atm_demo.exe` prints `loaded N logical services from Windows registry` instead of
falling back to the INI. Remove later with `reg delete HKLM\SOFTWARE\XFS /f`.

## Troubleshooting
- **"xfs3x.dll not found"** → run from the binary directory (`cd build\Release`), or copy
  `xfs3x.dll` next to the EXE.
- **"no xfs_registry.ini / no conf"** → run from the binary directory (the files were copied
  there); or import the registry (step 5).
- **Firewall prompt** on first `issuer.exe`/`acquirer_switch.exe` → allow it; they bind to
  `127.0.0.1` only.
- **MSVC compile error** on a POSIX-ism → tell me the message; these are quick one-line
  `#ifdef _WIN32` fix-ups.


---

📡 Signals: [free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
