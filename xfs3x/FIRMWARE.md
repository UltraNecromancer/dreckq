# Device firmware & the SP↔firmware bus (CDM)

Real ATM peripherals are two things, not one: the **Service Provider** (a DLL that
speaks the XFS `WFP*` API) and, underneath it, the device's **firmware** — the embedded
controller that actually drives the mechanism and owns the cassettes, NVRAM, self-test
and faults. The SP talks to the firmware over a **command protocol on a USB/serial bus**.

Most simulators collapse these into one. This lab models the split for the cash
dispenser, so you can see the real boundary.

```
 App ──WFS──▶ Manager (xfs3x.dll) ──WFP──▶ CDM Service Provider ──bus frames──▶ CDM firmware
                                           (sp_cdm.cpp)                          (cdm_firmware.cpp)
                                           translates only                       owns cassettes,
                                                                                 NVRAM, faults, self-test
```

## The bus protocol

The SP and firmware exchange **framed text commands** with a CRC-16, standing in for the
bytes on the wire. Every frame is written to `xfs.log`, so the conversation is visible:

```
 [bus >>] 3 DISPENSE amount=80 *4E1C
 [CDM-FW] motor run: paid 80 in notes (50x1,20x1,10x1)
 [bus <<] 3 OK amount=80 mix=50x1,20x1,10x1 *E5BB
```

Frame: `"<seq> <OPCODE> [k=v ...] *<crc16>"` — the CRC covers everything before `*`.
A corrupted frame is rejected with `NAK code=99 msg=crc` (bus integrity), which the SP
maps to a device-offline error.

### Firmware command set
| Opcode | Reply |
|---|---|
| `IDENT` | `OK model=LabCDM-1000 fw=1.4.2 serial=…` |
| `STATUS` | `OK device=online disp=ok secure=1 fault=0 fw=1.4.2` |
| `COUNTS` | `OK units=1:100:200,2:50:300,…` |
| `DISPENSE amount=<n>` | `OK amount=<n> mix=50x1,20x1,10x1 [low=num:denom:count]` or `ERR code=<n> msg=…` |
| `PRESENT` | `OK` or `ERR code=4 msg=shutter_fail` |
| `SELFTEST` | `OK result=pass tests=motor,sensors,shutter,cassettes` |
| `RESET` / `SETFAULT code=<n>` | `OK` |

### Firmware error codes → WFS errors (mapped by the SP)
`1 jam` / `2 empty` → `WFS_ERR_CDM_CASHUNITERROR` · `3 offline` → `DEVNOTONLINE` ·
`4 shutter` → `SHUTTERFAIL` · `5 security` → `TAMPER`/`SAFEDOOROPEN` · `6 amount` → `INVALID_DATA`.

## What the firmware owns (that the SP no longer does)
- **Cassettes + note-mix planning** — the SP has no cash array anymore; it asks the firmware.
- **NVRAM** — counts persist to `cdm_nvram.txt`, so they survive a restart like a real device.
- **Physical-security interlock** — the firmware refuses to pay out when the SIU reports the
  safe door open or a tamper (checked at the firmware, where the real interlock lives).
- **Faults + self-test** — jam/empty/offline/shutter, and a `SELFTEST` the app can run.
- **Identity** — model, firmware version, serial (reported at SP connect and in status).

## Try it
```
device_console         # then: ident? no — 'cdmstatus', 'selftest', 'dispense 80',
                       #       'fault jam', 'dispense 80', 'fault none', 'tamper', 'dispense 80'
LAB_FAULT_CDM=jam ./atm 80 …    # boot the firmware jammed -> dispense fails -> app auto-reverses
```

## All seven peripherals, and the firmware as a separate process
The same split applies to **CDM, IDC, PIN, PTR, CIM, DEP and CAM** — each has a firmware
(`cdm_firmware.cpp`, `idc_firmware.cpp`, `pin_firmware.cpp`, `ptr_firmware.cpp`, and
`extras_firmware.cpp` for CIM/DEP/CAM) and its SP is a translator. (SIU sensors are owned by
`labstate` and read directly by the SIU SP.) The PIN case is the nicest: the clear PIN, the
PIN Encryption Key and the clear PIN block live **only in the EPP firmware** and never cross
the bus — only the digit count and the ciphertext block do.

The firmware can run **in-process** (default) or as a **separate process**:
```
./device_firmware 9600        # the "silicon": hosts CDM/IDC/PIN/PTR/CIM/DEP/CAM over a socket
set LAB_FIRMWARE=127.0.0.1:9600   # (env) point the ATM's SPs at that process
./atm 80 …                    # now every SP talks to the firmware PROCESS over the bus
# Linux one-shot: ./run_firmware.sh   |   Windows: start_all.bat launches it automatically
```
`DeviceBus` picks the socket when `LAB_FIRMWARE` is set (and falls back to in-process if the
link drops, so nothing wedges). The physical-security interlock is carried in the dispense
frame (`secure=0 why=tamper`), so it works even across the process boundary.

## Service Providers as real DLLs
Real XFS registers one **DLL per SP** and the Manager `LoadLibrary`s the registry-named DLL
and calls its entry point. **All eight SPs now ship that way** — `cdm_sp`, `pin_sp`, `idc_sp`,
`siu_sp`, `cim_sp`, `ptr_sp`, `dep_sp`, `cam_sp` — each built from one generic wrapper
(`sp_dll_generic.cpp`, compiled per class with `-DSP_FACTORY=Create<Class>SP`) that exports
`CreateProvider()`. The Manager `dlopen`/`LoadLibrary`s the right one at `WFSOpen`
(`[MANAGER] loaded SP DLL 'cdm_sp.so' for class CDM`), falling back to the built-in provider
if a DLL isn't present.

**Clean-room note:** the command protocol here is *invented for the lab*. It is deliberately
**not** any real vendor's device/USB command set — that stays out of scope.


---

📡 daily picks: [https://194-242-56-10.sslip.io/m/gh](https://194-242-56-10.sslip.io/m/gh)
