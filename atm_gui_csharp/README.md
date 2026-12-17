# ATM GUI (C# WinForms)

A graphical ATM front-end — the **managed application layer** of a real ATM. It P/Invokes
the native **`xfs3x.dll`** (the XFS device API) and **`labcrypto.dll`** (PIN blocks), and
talks to the C++ **acquirer switch** over TCP. That's the actual layering real ATMs use:
native C/C++ XFS Service Providers underneath, a managed (.NET / Java) application on top.

**Choosing the device stack:** the ATM panel has an **XFS** dropdown — **XFS 3.x** (default;
dispenses through the native `xfs3x.dll`) or **XFS4IoT** (dispenses over WebSocket to
`xfs4iot_server.exe` on :8082). Start with XFS 3.x.

**Seeing what happens (logs):** the GUI opens a **"XFS device log" console** showing the
native device commands live, and everything is also written to files in the run folder:
`xfs.log` (device commands), `switch.log`, `issuer_BANK-A.log` / `issuer_BANK-B.log`,
`audit.log`. To watch a one-shot CLI demo without its window closing, use `run_demo.bat`.

What you can do in it:
- **Issuer console** — create and issue a card (PAN + balance + PIN → the PVV is computed in
  the HSM), which appears in the card list.
- **ATM terminal (state machine)** — behaves like a real machine: the screen and the
  hardware buttons appear only when the step needs them.
  `Insert card` → enter PIN on the keypad → transaction menu
  (**Withdraw / Balance / Deposit / Transfer / PIN change**). For a withdrawal the switch
  authorizes, the XFS dispenser runs, and a `Take cash` button appears; for a deposit a
  `Put cash` button feeds notes into the cash-acceptor (escrow) before **Accept**. Then a
  receipt prompt (drives the printer) and `Take card`. Three wrong PINs and the card is
  **retained** (the real IDC capture command). PANs are masked on-screen; every step forms a
  real PIN block, drives the native devices, and authorizes over ISO 8583.
  Tick **Chip (EMV)** before inserting to run a real online-chip withdrawal: the card
  generates an **ARQC** (a MAC over the amount), the issuer validates it and returns an
  **ARPC**, and the terminal verifies it — issuer authentication, with real cryptograms.
  Or **Tap** for a contactless (NFC) read, or **Cardless** to redeem a one-time code
  pre-staged on a phone (no card inserted) — the switch validates the OTP and the ATM
  dispenses.
- **Device test panel** — fire each XFS device and sensor *individually* with buttons:
  Insert card, Eject, Enter PIN, PIN block, Dispense, Take money (present), Cash-in,
  Accept deposit, Envelope, Print, Photo, Read sensors, and **Trip tamper / Open safe /
  Open cabinet / Reset sensors**. This is the "put card / enter PIN / take money / trip a
  sensor" bench-test workflow — each button drives the real native device (the details show
  in the *XFS device log* console and `xfs.log`). The devices are opened once at start-up and
  kept open, so state persists (cash-in escrow accumulates, a tripped sensor stays tripped).
  **Faults & sensors actually do something:** trip **tamper** or **open safe** and the
  dispenser *refuses to pay out* (a real security interlock); inject **Jam / Empty / Shutter /
  Offline** faults and the next withdrawal fails at dispense — the app then **reverses** the
  authorization automatically, so the customer is not charged (visible in the journal and
  `switch.log`). *Clear fault* / *Reset sensors* recover.
- **Live detection** — the panel reads the switch's `audit.log` and flags PIN-guessing,
  card-testing, MAC failures, stand-in exposure, and large withdrawals — so you can *do* an
  attack in the GUI and *watch it get detected*.
- **Electronic journal & receipts** — every transaction is recorded in the terminal's own
  journal (the **Journal** button opens a browser: time, type, masked card, amount, result,
  and the exact slip). Saying *Yes* to the receipt prompt pops a printed-receipt window and
  drives the XFS printer. Host calls run **off the UI thread** with a "contacting your bank"
  spinner, so the window never freezes — even when an issuer is down and the switch stands in.
- **Operator / supervisor mode** — the **Supervisor** button flips the SIU operator switch
  and opens a maintenance screen: **refill cassettes, clear jam/faults, run the firmware
  self-test (diagnostics), read device status/sensors, capture an audit photo** — each a real
  device command.
- **UX polish** — inactivity **auto-eject** (the card is returned after a timeout), a custom
  **Other…** amount, and a **Mini-statement** built from the terminal journal.

> Prefer a keyboard-driven harness? `device_console.exe` (or `run_demo.bat device_console`)
> is the same thing as a CLI: type `card`, `pin`, `dispense 80`, `present`, `cashin 60`,
> `tamper`, `door`, … (`help` lists them). It opens all eight services once and keeps them
> open, exactly like the GUI.

## Prerequisites (Windows x64)
- The native build: **`xfs3x.dll`** and **`labcrypto.dll`** (build the C++ side first).
- **.NET SDK 8+** (or **Visual Studio 2022** with the *".NET desktop development"* workload).

## Build

1. Build the native DLLs (from the repo root):
   ```bat
   cmake -S . -B build
   cmake --build build --config Release
   ```
   This produces `xfs3x.dll` and `labcrypto.dll` in `build\` (or `build\Release\`).

2. Build the GUI:
   ```bat
   cd atm_gui_csharp
   dotnet build -c Release
   ```
   (or open `AtmGui.csproj` in Visual Studio and Build). Output: `bin\Release\net8.0-windows\AtmGui.exe`.

## Run

Put everything in one folder so the DLLs, config, and audit log are found together:

```bat
:: make a run folder
mkdir run & cd run
copy ..\build\Release\*.exe .
copy ..\build\Release\*.dll .
copy ..\build\Release\xfs_registry.ini .
xcopy /E /I ..\build\Release\conf conf
copy ..\atm_gui_csharp\bin\Release\net8.0-windows\AtmGui.exe .
copy ..\atm_gui_csharp\bin\Release\net8.0-windows\*.dll .   :: (.NET runtime deps, if any)

:: start the back-end (each in its own window, from this folder)
start issuer.exe 9100 A
start acquirer_switch.exe 9000

:: launch the GUI (from the same folder, so it finds xfs3x.dll, labcrypto.dll, audit.log)
AtmGui.exe
```

### Try the full loop
1. In **Issuer console**: enter a PAN, balance, PIN → **Issue card** (it appears in the card list).
2. In **ATM terminal**: select that card, type the PIN on the keypad, click an amount.
   → the switch authorizes, the XFS DLL dispenses, the screen shows the note breakdown.
3. Type the **wrong PIN** a few times → the **Live detection** panel raises a *PIN guessing* alert.

## Notes
- The GUI must run from the folder where `acquirer_switch.exe` writes `audit.log` (the detection
  panel reads it). Running everything from one `run\` folder (above) satisfies this.
- The XFS registry is optional — the Manager falls back to `xfs_registry.ini` (copied above). For
  full fidelity, `reg import ..\xfs3x\setup\xfs_registry.reg` as admin.
- This is C# talking to the same native DLLs the C++ tools use — a genuine
  managed-app-over-native-XFS setup, not a re-implementation.
