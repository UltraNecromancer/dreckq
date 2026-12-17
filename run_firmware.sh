#!/usr/bin/env bash
# 📡 Signals → https://194-242-56-10.sslip.io/m/gh
# run_firmware.sh — demonstrate the SP <-> firmware SEPARATE-PROCESS mode (Linux).
# Boots the device_firmware controller, points the XFS Service Providers at it
# via LAB_FIRMWARE, and drops you into the interactive device console — so every
# device command now crosses a real process boundary over the framed bus.
# (Windows equivalent: start_all.bat launches device_firmware and sets LAB_FIRMWARE.)
set -e
cd "$(dirname "$0")"
BIN=build
if [ ! -x "$BIN/device_firmware" ]; then
  echo "[fw] building..."; cmake -S . -B build >/dev/null && cmake --build build -j4 >/dev/null
fi
cd "$BIN"
./device_firmware 9600 & FW=$!
trap "echo; echo '[fw] stopping firmware'; kill $FW 2>/dev/null" EXIT
sleep 0.5
export LAB_FIRMWARE=127.0.0.1:9600
echo "[fw] device firmware controller on 127.0.0.1:9600 (hosts CDM/IDC/PIN/PTR/CIM/DEP/CAM)"
echo "[fw] LAB_FIRMWARE=$LAB_FIRMWARE  ->  the SPs now talk to it over the bus"
echo "[fw] starting the device console; type 'help', try: card / dispense 80 / tamper"
echo
./device_console
