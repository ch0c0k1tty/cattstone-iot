#!/usr/bin/env bash
# Drive a running hub (started with --sim --dev) through the main simulated cases.
# Usage: MITTY_TOKEN=<token> hub/scripts/sim-demo.sh [http://127.0.0.1:8080]
set -euo pipefail
HUB="${1:-http://127.0.0.1:8080}"
: "${MITTY_TOKEN:?Set MITTY_TOKEN to the hub token}"
AUTH=(-H "Authorization: Bearer ${MITTY_TOKEN}" -H "Content-Type: application/json")

sim()   { echo "> sim $1"; curl -fsS "${AUTH[@]}" -X POST -d "$1" "$HUB/dev/sim"; echo; }
pump()  {
  # The hub accepts expiries up to 5 minutes ahead of its clock; this assumes the hub runs on this machine.
  local exp; exp="$(date -u -d "+${2:-30} seconds" +%Y-%m-%dT%H:%M:%SZ 2>/dev/null || date -u -v+"${2:-30}"S +%Y-%m-%dT%H:%M:%SZ)"
  echo "> pump $1"
  curl -sS "${AUTH[@]}" -X POST -d "{\"state\":\"$1\",\"durationSeconds\":5,\"expiresAt\":\"$exp\"}" \
    "$HUB/api/v1/parts/plant-pump/commands"; echo
}
state() { curl -fsS "${AUTH[@]}" "$HUB/api/v1/parts/plant-pump"; echo; }

echo "== Normal run";            sim '{"tankLevel":60,"soilMoisture":25}'; pump on; sleep 2; state
echo "== Slow confirmation";     sim '{"confirmDelayMs":4000}'; pump off; state; sleep 5; state
echo "== Dropped output";        sim '{"confirmDelayMs":200,"dropOutputs":1}'; pump on 3; sleep 2; state; sleep 3; state  # expires unconfirmed
echo "== Low tank is refused";   sim '{"tankLevel":5}'; sleep 1; pump on
echo "== Bud offline";           sim '{"online":false}'; sleep 2; pump on
echo "== Bud back online";       sim '{"online":true,"tankLevel":60}'; sleep 2; state
