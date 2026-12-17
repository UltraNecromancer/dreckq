# Contributing

Thanks for your interest in the XFS ATM Lab. This is an educational simulator; contributions
that make it a better learning/teaching/research tool are welcome.

## Ground rules (please read)

This project stays a **safe, clean-room lab**. Contributions must keep it that way:

- **Public specs only.** Implement from published standards (CEN/XFS, ISO 8583, ISO 9564,
  EMV, TR-31, RFC 6455). Do **not** add vendor SDKs, proprietary headers, or
  reverse-engineered code.
- **No real data or keys.** Use published test PANs and clearly-labeled non-secret lab keys.
  Never commit real cardholder data, real keys, or secrets.
- **Closed-loop.** Keep components loopback-only and non-interoperable with real terminals,
  hosts, or networks. Do **not** add real terminal wire protocols (e.g. NDC/DDC) or anything
  that could drive physical ATM hardware.
- **Label simplifications.** Where a primitive is simplified vs. the real spec, say so in a
  comment and in the relevant doc.

Contributions that would turn the lab into something usable against real equipment will not
be accepted.

## How to contribute

1. Fork and create a feature branch.
2. Keep changes focused; match the surrounding code style (C++11, small self-contained
   files, heavy comments explaining the *why*).
3. Build and run the relevant demo(s) to verify:
   ```bash
   cmake -S . -B build && cmake --build build -j4
   ./build/<the demo you touched>
   ```
4. Update the relevant doc (each subsystem has a README/`.md`) and, if you closed a gap,
   tick it in `GAP_ANALYSIS.md`.
5. Open a pull request describing what you changed and how you tested it.

## Good first issues

From `GAP_ANALYSIS.md` — all clean-room, all in-scope:

- EMV **offline data authentication** (SDA/DDA/CDA) and issuer scripts.
- More XFS device classes: **BCR** (barcode), **TTU** (text terminal), **VDM**.
- **NFC/contactless** read on the IDC service.
- **EMV over ISO 8583 field 55** — carry the ARQC/ARPC through the switch/issuer.
- Wire the **secure channel** into the live switch↔issuer sockets.
- XFS4IoT **CardReader / PinPad** services + the async event model.
- A **WiX registry fragment** so the `.msi` sets the XFS registry like the NSIS `.exe` does.

## Code of conduct

Be respectful and constructive. Assume good faith. Keep discussion technical.


---

📡 free trading signals — daily picks → [https://194-242-56-10.sslip.io/m/gh](https://194-242-56-10.sslip.io/m/gh)
