#!/usr/bin/env bash
# run_ecosystem.sh — boot the full ATM ecosystem locally (loopback, closed-loop).
#   two issuers (BANK-A, BANK-B) + the acquirer switch.  Ctrl-C to stop.
set -e
cd "$(dirname "$0")/switch_sim"
make >/dev/null
echo "[eco] building done; starting issuers + switch"
./issuer 9100 A & A=$!
./issuer 9200 B & B=$!
sleep 1
./acquirer_switch 9000 & S=$!
trap "echo; echo '[eco] stopping'; kill $A $B $S 2>/dev/null" EXIT
echo "[eco] up: issuer-A :9100  issuer-B :9200  switch :9000"
echo "[eco] now run ./run_fleet.sh in another terminal, then ./build/audit_monitor audit.log"
wait
