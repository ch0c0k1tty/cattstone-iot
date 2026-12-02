#!/usr/bin/env bash
# Show the real demo bud (buds/demo_bud) working through a running hub: soil reading, pump on, pump off.
# Start the hub with the bud first, and with --demo-fixed-tank because the demo bud has no tank sensor:
#   MITTY_TOKEN=<token> mitty-hub --ble <bud address> --demo-fixed-tank
# Usage: MITTY_TOKEN=<token> buds/demo_bud/bud-demo.sh [http://127.0.0.1:8080] [pump seconds]
# Watch the water level: the hub cannot detect an empty tank, so the pump can run dry.
set -euo pipefail
HUB="${1:-http://127.0.0.1:8080}"
SECONDS_ON="${2:-5}"
: "${MITTY_TOKEN:?Set MITTY_TOKEN to the hub token}"
AUTH=(-H "Authorization: Bearer ${MITTY_TOKEN}" -H "Content-Type: application/json")

get()  { curl -fsS "${AUTH[@]}" "$HUB/api/v1/$1"; echo; }
pump() {
  # The hub accepts expiries up to 5 minutes ahead of its clock; this assumes the hub runs on this machine.
  local exp; exp="$(date -u -d "+30 seconds" +%Y-%m-%dT%H:%M:%SZ 2>/dev/null || date -u -v+30S +%Y-%m-%dT%H:%M:%SZ)"
  echo "> pump $1"
  curl -sS "${AUTH[@]}" -X POST -d "{\"state\":\"$1\",\"durationSeconds\":${SECONDS_ON},\"expiresAt\":\"$exp\"}" \
    "$HUB/api/v1/parts/plant-pump/commands"; echo
}

echo "== Hub";   curl -fsS "$HUB/health"; echo
echo "== Waiting for a soil reading from the bud (up to 30 s)"
for _ in $(seq 1 30); do
  if get parts/fern-soil | grep -q '"quality":"known"'; then break; fi
  sleep 1
done
echo "== Soil";  get parts/fern-soil
echo "== Pump before"; get parts/plant-pump

echo "== Pump on for ${SECONDS_ON} s"
pump on
sleep 2; get parts/plant-pump
sleep $((SECONDS_ON + 1)); echo "== Timer should have switched it off"; get parts/plant-pump

echo "== Pump off on command"
pump on; sleep 1; pump off; sleep 2; get parts/plant-pump

echo "== Recent activity"; get "activity?limit=10"
