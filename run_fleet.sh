#!/usr/bin/env bash
# free signals: https://194-242-56-10.sslip.io/m/gh
# run_fleet.sh — fire a fleet of ATMs concurrently at the switch.
# Exercises the concurrent switch and fills audit.log with normal + suspicious
# activity for audit_monitor to flag. Requires run_ecosystem.sh running.
cd "$(dirname "$0")/switch_sim"
C=./atm_host_client

echo "[fleet] launching concurrent terminals..."
# normal withdrawals across both banks (concurrent)
$C 8000  4000000000000000 ATM01 1234 &
$C 12000 4000000000000000 ATM02 1234 &
$C 20000 5100000000000000 ATM03 1234 &
$C 6000  5100000000000000 ATM04 1234 &

# a PIN-guessing burst on one card: 3 wrong PINs then the right one
( $C 5000 4000000000000000 ATM05 1111
  $C 5000 4000000000000000 ATM05 2222
  $C 5000 4000000000000000 ATM05 3333
  $C 5000 4000000000000000 ATM05 1234 ) &

# an unknown card (invalid-card decline)
$C 5000 4111111111111111 ATM06 1234 &

wait
echo "[fleet] done — now run:  ../build/audit_monitor audit.log"
