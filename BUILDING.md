# Building and Running Mitty

This guide covers building the hub, running its tests, building the dashboard, and running everything together on your computer. By default the hub uses a **simulated bud**, so you don't need any hardware. Section 6 covers connecting a real bud over Bluetooth.

## Requirements

| Tool | Version | Needed for |
|---|---|---|
| C++ compiler (`g++` or `clang++`) | C++17 support | The hub |
| CMake | 3.16 or newer | The hub |
| Node.js and npm | Node 20.19+ or 22.12+ (required by Vite 8) | The dashboard |
| Git | Any recent version | Getting the code |

The hub uses Linux and macOS socket calls. On Windows, use WSL.

Install the tools:

```bash
# macOS
xcode-select --install
brew install cmake node openssl@3

# Ubuntu / Debian
sudo apt install build-essential cmake libssl-dev nodejs npm
```

Check your versions:

```bash
cmake --version
node --version
```

## 1. Get the code

```bash
git clone https://github.com/ch0c0k1tty/cattstone-iot.git
cd cattstone-iot
```

If you already have it, update `main`:

```bash
git switch main
git pull
```

## 2. Build and test the hub

From the repo root:

```bash
cmake -S hub -B hub/build
cmake --build hub/build --parallel
ctest --test-dir hub/build --output-on-failure
```

The tests should end with `100% tests passed`. For the full check list, run `./hub/build/hub-tests`, which should print `157 checks, 0 failures`.

## 3. Build the dashboard

You can let CMake build the dashboard for you, or build it by hand.

### Option A: with CMake

Turn on the dashboard option and build again:

```bash
cmake -S hub -B hub/build -DMITTY_BUILD_DASHBOARD=ON
cmake --build hub/build --parallel
```

The first build runs `npm ci`, which takes a minute. Later builds only rebuild the dashboard when its files change.

### Option B: by hand

```bash
cd frontend
npm ci
npm run build:hub
cd ..
```

Either way, the built dashboard ends up in `frontend/dist`.

Use `build:hub`, not `build`. Plain `build` makes the demo-data version, which doesn't connect to the hub.

## 4. Run the hub with the dashboard

The hub needs a secret token of at least 16 characters. Generate one, then start the hub:

```bash
export MITTY_TOKEN="$(head -c 24 /dev/urandom | base64 | tr -d '=+/')"
echo "$MITTY_TOKEN"   # copy this; you'll paste it into the dashboard

./hub/build/mitty-hub --sim --dev \
  --static-dir frontend/dist \
  --watering-interval-seconds 60
```

You should see:

```text
Mitty hub listening on http://127.0.0.1:8080 (simulated bud, dev controls on, dashboard on)
```

Then:

1. Open http://127.0.0.1:8080.
2. Paste the token on the **Connect to your hub** screen.
3. Open **Parts**. You should see the Windowsill bud, the soil and tank sensors, and the pump.

Press `Ctrl+C` to stop the hub.

Never commit your token. Generate one per machine, and set it in your shell or your IDE's run configuration.

## 5. Try the simulation

With the hub running, open a second terminal and set the same token:

```bash
export MITTY_TOKEN="<your token>"
H=http://127.0.0.1:8080
AUTH="Authorization: Bearer $MITTY_TOKEN"

# Make the soil dry. Watering should start within one interval.
curl -H "$AUTH" -X POST -d '{"soilMoisture":20}' $H/dev/sim

# Make the tank low. The pump will be blocked.
curl -H "$AUTH" -X POST -d '{"tankLevel":5}' $H/dev/sim

# See what happened.
curl -H "$AUTH" "$H/api/v1/activity?limit=10"
```

Other `/dev/sim` fields:

| Field | Effect |
|---|---|
| `soilMoisture`, `tankLevel` | Set the simulated readings (percent) |
| `online` | `false` disconnects the bud, `true` reconnects it |
| `confirmDelayMs` | Delay the bud's confirmations (0 to 60000 ms) |
| `dropOutputs` | Lose the next N commands, as if the radio dropped them |

To run every case at once, run the demo script. It covers a normal run, a slow confirmation, a dropped command, a low tank, and a disconnect:

```bash
hub/scripts/sim-demo.sh http://127.0.0.1:8080
```

## 6. Run with a real bud

The hub can also connect to a real bud over Bluetooth Low Energy. This needs a Linux computer with Bluetooth, such as a Raspberry Pi. It doesn't work on macOS or Windows, so use `--sim` there. The bud's firmware must follow [shared/ble_transport.md](shared/ble_transport.md).

1. Turn on Bluetooth and find the bud's address. It advertises a name that starts with `Mitty`:

   ```bash
   bluetoothctl power on
   bluetoothctl --timeout 10 scan le
   ```

2. Start the hub with the bud's address and the bud's 16-byte key as 32 hex digits. The key below is the demo bud's (`mitty-demo-key01` in `buds/demo_bud/demo_bud.ino`):

   ```bash
   export MITTY_TOKEN=<your token>
   export MITTY_BUD_KEY=6d697474792d64656d6f2d6b65793031
   sudo -E ./hub/build/mitty-hub --ble AA:BB:CC:DD:EE:FF \
     --static-dir frontend/dist --demo-fixed-tank
   ```

   - Opening a Bluetooth socket needs root, so this uses `sudo -E`, which keeps your variables. To run without `sudo`, run `sudo setcap cap_net_raw,cap_net_admin+eip hub/build/mitty-hub` once after each build.
   - Leave out `--demo-fixed-tank` if the bud has a tank sensor.
   - If the bud uses a random address, add `--ble-random-address`.
   - The hub asks Linux for an encrypted link, and Linux pairs with the bud on the first connection (Just Works, no PIN).

3. The hub prints `BLE: connected to ... (MTU ...)` once it's connected, and the dashboard shows the bud online after the bud says hello. If the link drops, the hub keeps trying to reconnect every 3 seconds.

`--dev` and `/dev/sim` only work with `--sim`.

## Hub options

| Option | Meaning |
|---|---|
| `--sim` | Uses the simulated bud. Use this or `--ble`. |
| `--ble <address>` | Connects to a real bud over Bluetooth, on Linux only. Needs `MITTY_BUD_KEY`. See section 6. |
| `--ble-random-address` | The bud's Bluetooth address is random, not public. |
| `--static-dir <path>` | Serve the built dashboard from this folder. Without it, the hub serves only the API. |
| `--dev` | Enables `POST /dev/sim`. Only with `--sim`, and only on `127.0.0.1`. |
| `--port <n>` | Port to listen on. Default `8080`. |
| `--bind <ipv4>` | Address to listen on. Default `127.0.0.1`. Any other address exposes the hub on your network without encryption. |
| `--watering-interval-seconds <n>` | How often the watering action checks the soil. Default `1800`. |
| `--demo-fixed-tank` | **Demo only**, for a bud with no tank sensor. The hub reports a fixed 50% tank level, so it can't stop the pump running dry. |

## Running in CLion

1. **File → Open** the repo folder. CLion loads `hub/CMakeLists.txt`.
2. To build the dashboard too, go to **Settings → Build, Execution, Deployment → CMake** and add `-DMITTY_BUILD_DASHBOARD=ON` to **CMake options**. Only CMake flags go here, not hub options.
3. Go to **Run → Edit Configurations → mitty-hub** and fill in:
   - **Program arguments:** `--sim --dev --static-dir $PROJECT_DIR$/frontend/dist --watering-interval-seconds 60`
   - **Environment variables:** `MITTY_TOKEN=<your token>`
4. Click **Run**. To run the tests, use the **hub-tests** or **All CTest** configuration.

## Checking the dashboard code

Run these from `frontend` before opening a pull request:

```bash
npm run typecheck
npm run lint
npm run format:check
npm test
npm run build:hub
```

The Dashboard checks workflow runs the same checks, plus the demo build, on every pull request that changes `frontend`.

## Troubleshooting

| Problem | Fix |
|---|---|
| `Set MITTY_TOKEN to a secret of at least 16 characters` | The variable is missing or too short. In CLion, check the run configuration's environment variables. |
| `Address already in use` | Another program is using port 8080. Add `--port 8081`. |
| `Dashboard folder not found` or `No index.html` | The `--static-dir` path is wrong, or the dashboard hasn't been built. |
| The page says **Demo Mode** | It was built with `npm run build` instead of `npm run build:hub`. Rebuild it, then hard-refresh with `Cmd+Shift+R`. |
| `npm was not found` during the CMake build | CLion can't see Node. Add your Node folder to `PATH` in the CMake profile's **Environment** field. |
| `Unknown argument --static-dir` from CMake | Hub options were put in **CMake options**. Move them to the run configuration's **Program arguments**. |
| `BLE needs Linux` | `--ble` only works on Linux. Use `--sim` on macOS and Windows. |
| `Could not open a Bluetooth socket` | The computer has no Bluetooth adapter, or it's off. Run `bluetoothctl power on`. |
| `connect: Operation not permitted` | Run with `sudo -E`, or use `setcap` as in section 6. |
| `the bud did not answer` | Check the address with `bluetoothctl scan le`, and check that the bud is on and advertising. Add `--ble-random-address` if its address is random. |
| `setup failed: the bud allows an MTU of 23` | In the bud's firmware, call `BLEDevice::setMTU()` with at least 67 before advertising. |
| `setup failed: the bud has no Mitty bud service` | The bud's service UUID doesn't match [shared/ble_transport.md](shared/ble_transport.md). |
| Connected, but the bud never shows online | The bud's key doesn't match `MITTY_BUD_KEY`, so the hub drops its frames. Or the link isn't encrypted, so the bud never says hello. If the bud kept a bond from an earlier hub, erase its flash, and run `bluetoothctl remove <address>` on the hub. |
| `npm run dev:hub` can't reach the hub | The Vite dev server has no proxy to the hub yet. Use the hub-served build from step 4. |

## Current limits

- Bluetooth connects to one bud by its address. Pairing is Just Works, and the demo bud's key is written in its source.
- Nothing is saved to disk, so a restart clears history.
- Sign-in uses one shared token over plain HTTP, so keep the hub on `127.0.0.1`.
- The dashboard checks for updates every 5 seconds, because live updates aren't built yet.
- The Dashboard and Automations tabs are still placeholders.
