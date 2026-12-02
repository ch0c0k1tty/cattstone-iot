# Mitty hub (MVP prototype)

A small C++17 hub that runs the watering example end to end against a **simulated bud**,
or a real bud over Bluetooth Low Energy on Linux. It also serves the React dashboard.

## Build and test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

No third-party libraries are needed. You need a C++17 compiler, CMake 3.16+, and Linux or macOS.
GitHub Actions runs the same build and tests on every push that changes `hub/` (`.github/workflows/hub-ci.yml`).

## Run with the dashboard

1. Build the dashboard in hub mode: `cd frontend/mitty-dashboard && npm ci && npm run build:hub`. That creates `frontend/mitty-dashboard/dist`.
2. Start the hub:

```bash
export MITTY_TOKEN="$(head -c 24 /dev/urandom | base64 | tr -d '=+/')"
echo "$MITTY_TOKEN"     # you will paste this into the dashboard once
./build/mitty-hub --sim --dev --static-dir ../frontend/mitty-dashboard/dist --watering-interval-seconds 60
```

3. Open http://127.0.0.1:8080 and paste the token.

Without `--static-dir` the hub serves only the API. The dashboard files are public; every `/api/` call needs the token.

## How the dashboard authenticates

- The hub reads one shared secret from the `MITTY_TOKEN` environment variable at startup and refuses to start if it is shorter than 16 characters.
- Every `/api/` and `/dev/` request needs `Authorization: Bearer <token>`. Only `GET /health` and the dashboard's static files are public.
- The dashboard asks for the token once on its sign-in screen and keeps it in the tab's `sessionStorage`, so closing the tab signs you out. It never puts the token in a URL.
- Never commit a token. Generate one per machine (see above) and set it in your shell or your IDE's run configuration.
- The hub binds to `127.0.0.1` by default and has no TLS yet, so keep it on loopback until protected LAN access exists.

## Simulated bud

`POST /dev/sim` (only with `--dev`) changes the simulated bud. Fields are optional:

| Field | Effect |
|---|---|
| `soilMoisture`, `tankLevel` | Set the simulated readings (percent). |
| `online` | `false` disconnects the bud; `true` reconnects it. |
| `confirmDelayMs` | Delay output reports by 0 to 60000 ms (default 200). |
| `dropOutputs` | Lose the next 0 to 100 output requests, as if the radio dropped them. |

`scripts/sim-demo.sh` drives a running hub through a normal run, a slow confirmation, a dropped output, a low tank, and a disconnect:

```bash
MITTY_TOKEN="$MITTY_TOKEN" hub/scripts/sim-demo.sh http://127.0.0.1:8080
```

## Real bud over BLE

On Linux with Bluetooth, such as a Raspberry Pi:

```bash
MITTY_TOKEN=... MITTY_BUD_KEY=<key as hex> sudo -E ./build/mitty-hub --ble AA:BB:CC:DD:EE:FF --demo-fixed-tank
```

The bud must follow [shared/ble_transport.md](../shared/ble_transport.md). Find its address with `bluetoothctl scan le`. Without `sudo`, run `sudo setcap cap_net_raw,cap_net_admin+eip build/mitty-hub` once after each build. BUILDING.md section 6 has the full steps and fixes for common errors.

## Options

| Option | Meaning |
|---|---|
| `--sim` | Use the simulated bud. Use this or `--ble`. |
| `--ble <address>` | Connect to a real bud over BLE (Linux only). Needs `MITTY_BUD_KEY` set to the bud's 16-byte key as 32 hex digits. |
| `--ble-random-address` | The bud's address is random, not public. |
| `--static-dir <path>` | Serve the built dashboard from this folder. |
| `--dev` | Adds `POST /dev/sim` (change soil, tank, online). Only with `--sim`, and only on 127.0.0.1. |
| `--data-dir <path>` | Keep automations in `<path>/automations.json`. Without it they are kept in memory only. An unreadable file is renamed to `automations.json.bad` and the hub starts with none. |
| `--port <n>` | Default 8080. |
| `--bind <ipv4>` | Default 127.0.0.1. Anything else exposes the hub on your network without TLS. |
| `--watering-interval-seconds <n>` | Default 1800. |
| `--demo-fixed-tank` | **Demo only**, for hardware with no tank sensor. While the bud is online, the hub reports a fixed 50% tank level and ignores tank readings. It cannot detect an empty tank, so the pump (including automatic watering) can run dry. Watch the water level. |

Try the simulation (the token goes in a header, never in the URL):

```bash
curl -H "Authorization: Bearer $MITTY_TOKEN" -X POST -d '{"soilMoisture":20}' http://127.0.0.1:8080/dev/sim
curl -H "Authorization: Bearer $MITTY_TOKEN" -X POST -d '{"tankLevel":5}'      http://127.0.0.1:8080/dev/sim
curl -H "Authorization: Bearer $MITTY_TOKEN" "http://127.0.0.1:8080/api/v1/activity?limit=10"
```

## Endpoints implemented

`GET /health`, `GET /api/v1/system`, `/space`, `/buds`, `/faults`, `/parts`, `/parts/{id}`,
`/parts/{id}/readings` (sensor history), `/parts/{id}/state-history` (actor history, not in the OpenAPI file yet),
`POST /parts/{id}/commands`, `GET /commands/{id}`, `/activity`,
`GET /automations`, `PUT /automations/{id}`, `DELETE /automations/{id}` (the rule format in `shared/rule_format.md`).

## Layout

| File | Job |
|---|---|
| `src/hub.*` | State, safety checks, command tracking, history, watering action |
| `src/api.*` | Routing, auth, JSON shapes |
| `src/rule_check.*` | Checks an automation against the rule format and the hub's parts |
| `src/automations.*` | Stores automations in memory and in `automations.json` |
| `src/http.*` | Small HTTP server |
| `src/static_site.*` | Serves the dashboard `dist` folder safely |
| `src/sim.*` | Simulated bud |
| `src/bud_frame.*` | Encodes and decodes bud frames (`shared/message_format.md`) |
| `src/bud_session.*` | Speaks the frame protocol with a real bud and turns it into hub calls |
| `src/att_client.*` | Minimal GATT client for the Mitty bud service |
| `src/ble_linux.*` | Linux Bluetooth socket and reconnect loop |
| `scripts/sim-demo.sh` | Drives the simulated bud through its failure cases |
| `src/json.*` | Small JSON reader/writer |
| `tests/test_hub.cpp` | Hub, API, and simulation checks, no framework needed |
| `tests/bud_frame_test.cc` | Frame codec, checked against the bud's codec in `buds/src/protocol` |
| `tests/bud_session_test.cc` | Bud session with a fake bud |
| `tests/att_client_test.cc` | GATT client against a fake bud over a socket pair |

## Not done yet

- Choosing a bud and a pairing window. The hub connects to the address it's given, pairs with Just Works, and takes the bud's key from `MITTY_BUD_KEY` (see `shared/ble_transport.md`).
- WebSocket live updates. The dashboard polls every 5 seconds (one `/space` call plus one history call per part).
- Saving history to disk. A restart loses history and starts with unknown readings and no timed run. Automations are the only thing kept, with `--data-dir`.
- TLS, accounts, sessions, PIN login, login rate limits. One shared bearer token only, kept in the browser tab's session storage over plain HTTP.
- Builds, blueprints, import/export, settings, data deletion. The household is hard-coded.
- Running stored automations. The hub stores and checks them, but the watering rule that runs is still built in.
