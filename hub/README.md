# Mitty hub (MVP prototype)

A small C++17 hub that runs the watering example end to end against a **simulated bud**.
It also serves the React dashboard. The BLE transport is not built yet.

## Build and test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

No third-party libraries are needed. You need a C++17 compiler, CMake 3.16+, and Linux or macOS.
(The code was built and tested with `g++` directly. Please run the CMake build once to confirm `CMakeLists.txt`.)

## Run with the dashboard

1. Build the dashboard in hub mode (see `../../Downloads/mitty-hub-and-dashboard/INTEGRATION.md`). That creates `frontend/mitty-dashboard/dist`.
2. Start the hub:

```bash
export MITTY_TOKEN="$(head -c 24 /dev/urandom | base64 | tr -d '=+/')"
echo "$MITTY_TOKEN"     # you will paste this into the dashboard once
./build/mitty-hub --sim --dev --static-dir ../frontend/mitty-dashboard/dist --watering-interval-seconds 60
```

3. Open http://127.0.0.1:8080 and paste the token.

Without `--static-dir` the hub serves only the API. The dashboard files are public; every `/api/` call needs the token.

## Options

| Option | Meaning |
|---|---|
| `--sim` | Required for now. Uses the simulated bud. |
| `--static-dir <path>` | Serve the built dashboard from this folder. |
| `--dev` | Adds `POST /dev/sim` (change soil, tank, online). Only allowed on 127.0.0.1. |
| `--port <n>` | Default 8080. |
| `--bind <ipv4>` | Default 127.0.0.1. Anything else exposes the hub on your network without TLS. |
| `--watering-interval-seconds <n>` | Default 1800. |

Try the simulation (the token goes in a header, never in the URL):

```bash
curl -H "Authorization: Bearer $MITTY_TOKEN" -X POST -d '{"soilMoisture":20}' http://127.0.0.1:8080/dev/sim
curl -H "Authorization: Bearer $MITTY_TOKEN" -X POST -d '{"tankLevel":5}'      http://127.0.0.1:8080/dev/sim
curl -H "Authorization: Bearer $MITTY_TOKEN" "http://127.0.0.1:8080/api/v1/activity?limit=10"
```

## Endpoints implemented

`GET /health`, `GET /api/v1/system`, `/space`, `/buds`, `/faults`, `/parts`, `/parts/{id}`,
`/parts/{id}/readings` (sensor history), `/parts/{id}/state-history` (actor history, not in the OpenAPI file yet),
`POST /parts/{id}/commands`, `GET /commands/{id}`, `/activity`.

## Layout

| File | Job |
|---|---|
| `src/hub.*` | State, safety checks, command tracking, history, watering action |
| `src/api.*` | Routing, auth, JSON shapes |
| `src/http.*` | Small HTTP server |
| `src/static_site.*` | Serves the dashboard `dist` folder safely |
| `src/sim.*` | Simulated bud (replace with BLE transport later) |
| `src/json.*` | Small JSON reader/writer |
| `tests/test_hub.cpp` | 143 checks, no framework needed |

## Not done yet

- BLE transport and bud pairing.
- WebSocket live updates. The dashboard polls every 5 seconds (one `/space` call plus one history call per part).
- Saving anything to disk. A restart loses history and starts with unknown readings and no timed run.
- TLS, accounts, sessions, PIN login, login rate limits. One shared bearer token only, kept in the browser tab's session storage over plain HTTP.
- Builds, blueprints, actions, import/export, settings, data deletion. The household and watering rule are hard-coded.
