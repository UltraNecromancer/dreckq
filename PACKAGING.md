# Packaging & install — build vs. installer

`build_windows.bat` only **builds** (it needs CMake + a compiler). To *install* the lab on a
machine — especially one **without** a compiler — package it with **CPack** (already wired
into `CMakeLists.txt`). Same build, three delivery formats.

## First: build, then package

```bat
cmake -S . -B build
cmake --build build --config Release
cd build
```

Then pick a format:

| Command | Produces | Needs | Best for |
|---------|----------|-------|----------|
| `cpack -G ZIP`  | `XFS_ATM_Lab-1.0.0-*.zip`  | nothing (built in) | **portable** — unzip and run, no admin |
| `cpack -G NSIS` | `XFS_ATM_Lab-1.0.0-*.exe`  | [NSIS](https://nsis.sourceforge.io) installed | a real **setup.exe** (Start-menu, Program Files, uninstaller) |
| `cpack -G WIX`  | `XFS_ATM_Lab-1.0.0-*.msi`  | [WiX Toolset](https://wixtoolset.org) installed | an **MSI** for managed/enterprise deployment |

(On Linux, `cpack -G TGZ` / `ZIP` work the same — verified: the extracted `bin/` runs with
no build tree and no `LD_LIBRARY_PATH`.)

## What the package contains

```
bin/   all EXEs (incl. device_firmware, device_console, xfs4iot_server/client)
       + xfs3x.dll + the 8 per-SP DLLs (cdm_sp..cam_sp) + labcrypto.dll
       + xfs_registry.ini + switch.conf + emv.conf + conf/xfs_devices.conf
setup/ xfs_registry.reg   (import for the real Windows registry)
doc/   README, WINDOWS, GAP_ANALYSIS
```

The EXEs find the DLL beside them (RPATH `$ORIGIN` on Linux; same-dir search on Windows) and
read the config from `bin/`, so the package is self-contained.

## Recommendation

- **For a lab VM:** the **ZIP** is usually enough — unzip to `C:\XFS_ATM_Lab`, `cd bin`, run.
  No admin, no toolchain on the target.
- **For a polished setup:** build the **NSIS `.exe`** (simplest "real installer") or the
  **WiX `.msi`** (best for enterprise / clean uninstall / Group Policy).
- **Register the XFS services during install:** an NSIS/WiX installer can run
  `reg import setup\xfs_registry.reg` in a post-install step (and remove the keys on
  uninstall) so the Manager uses the real registry automatically. That's the extra step that
  makes it feel "installed well" rather than just copied.

## Target machine has NO compiler — the correct workflow

The **target** machines need nothing. You build the installer **once** on a build machine
that has the toolchain, then distribute the resulting `.exe`:

```
BUILD machine (has CMake + MSVC + NSIS)              TARGET machines (nothing)
──────────────────────────────────────              ─────────────────────────
1. cmake -S . -B build                               3. run XFS_ATM_Lab-1.0.0-win64.exe
2. cmake --build build --config Release                 (double-click; UAC prompt)
   cd build && cpack -G NSIS      ──► ship the .exe ►   -> installed, ready to run
```

The build machine can be your existing Windows VM. Only it needs a compiler + NSIS; every
other machine just runs the produced installer.

## What the turnkey NSIS installer does (already configured)

- Installs the prebuilt binaries + `xfs3x.dll` + config to **Program Files\XFS_ATM_Lab**.
- Adds **Start-menu shortcuts** (XFS ATM Demo / Async Demo / Devices Demo).
- **Imports the XFS registry** (`HKLM\SOFTWARE\XFS\...` — all 8 device classes) so the
  Manager discovers its Service Providers automatically, exactly like a production ATM.
- Provides an **uninstaller** that removes the files **and** the registry keys.
- Requests **administrator** (UAC) because Program Files + HKLM need elevation.

## To build the installer on the Windows VM

```bat
:: one-time on the build machine: install NSIS (nsis.sourceforge.io) or WiX for MSI
cmake -S . -B build
cmake --build build --config Release
cd build
cpack -G NSIS      ::  -> XFS_ATM_Lab-1.0.0-win64.exe   (the installer to distribute)
:: or:  cpack -G WIX   -> .msi   (needs the WiX Toolset)
```

## The two-line rule of thumb

- **Have a compiler on the machine?** → `build_windows.bat` is fine.
- **Target machines have no compiler / want a clean setup?** → build once, `cpack -G NSIS`
  (or `WIX`), ship the resulting `.exe`/`.msi`. Nothing is needed on the targets.
