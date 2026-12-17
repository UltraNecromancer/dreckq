# Doing it all in Visual Studio (build + installer, no command line)

Visual Studio 2022 has **built-in CMake support**, so it opens this project directly, and it
can produce the installer too. No NSIS-from-a-terminal required.

## Prerequisite
Visual Studio 2022 with the **"Desktop development with C++"** workload (it bundles CMake +
Ninja, so nothing else is needed to build).

## Build — two VS ways

### Way 1 — Open Folder (recommended, uses CMakePresets.json)
1. VS → **File ▸ Open ▸ Folder…** → pick the `XFS_Lab` folder.
2. VS detects `CMakeLists.txt` + `CMakePresets.json` and configures automatically.
   Pick the **"Windows MSVC (Ninja, Release)"** preset in the configuration dropdown.
3. **Build ▸ Build All.** Output goes to `build\` (`xfs3x.dll` + all EXEs).
4. To run/debug: pick a startup item (e.g. `atm_demo.exe`) from the toolbar and press F5.

### Way 2 — Generate a .sln and open it
If you prefer a classic solution:
1. Open the **Developer Command Prompt for VS** (or VS's built-in Terminal).
2. `cmake --preset vs2022`  → generates `build-vs\XFS_ATM_Lab.sln`.
3. Open that `.sln` in VS → **Build ▸ Build Solution.**

## The installer — two VS ways

### Way A — CPack from VS's Terminal (reuses everything already configured)
`View ▸ Terminal` in VS is a Developer prompt. Then:
```bat
cd build
cpack -G NSIS      ::  -> XFS_ATM_Lab-1.0.0-win64.exe   (needs NSIS installed)
:: or:  cpack -G WIX   -> .msi   (needs the WiX Toolset)
```
The **NSIS** installer is already turnkey (Start-menu shortcuts, imports `HKLM\SOFTWARE\XFS`,
uninstaller removes it). This is the least-effort route.

### Way B — a Setup Project inside the IDE (pure clicks, produces an MSI, no NSIS/WiX)
Use Microsoft's official installer-project type:
1. **Extensions ▸ Manage Extensions** → search **"Microsoft Visual Studio Installer
   Projects"** → install → restart VS.
2. **Add ▸ New Project ▸ Setup Project** to your solution.
3. In the setup project's **File System** editor: *Application Folder ▸ Add ▸ File* → add
   from `build\`: all the `.exe`, `xfs3x.dll`, `xfs_registry.ini`, `switch.conf`, and the
   `conf\xfs_devices.conf`.
4. **Registry** editor: recreate the keys from `xfs3x\setup\xfs_registry.reg` under
   `HKLM\SOFTWARE\XFS` (or add a **Custom Action** that runs
   `reg import "[TARGETDIR]setup\xfs_registry.reg"` on install).
5. **User's Programs Menu**: add shortcuts to the demos.
6. **Build** the setup project → you get a `.msi` (and a `setup.exe` bootstrapper).

## Which to pick

- Fastest turnkey installer with the registry already handled → **Way A + NSIS**
  (`cpack -G NSIS`).
- Want a Microsoft MSI made entirely in the IDE with GUI editors → **Way B** (Installer
  Projects extension).
- Enterprise MSI as code → **Way A + WiX** (`cpack -G WIX`).

In every case the **target machines still need nothing** — build the installer once here,
ship the `.exe`/`.msi`, run it anywhere.


---

📡 Signals: [free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
