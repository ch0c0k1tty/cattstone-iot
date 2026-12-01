# Mitty BLE Transport (Prototype)

How the frames in [message_format.md](message_format.md) travel over Bluetooth Low Energy between the hub and a bud. This covers the prototype. The shortcuts listed at the end will be replaced before release.

## Roles

* The hub is the BLE central and GATT client. The bud is the peripheral and GATT server.
* The bud advertises a name that starts with `Mitty`, and the Mitty bud service UUID.
* The hub connects to one bud at a time, by its Bluetooth address.

## GATT layout

| Item | UUID | Properties | Direction |
|------|------|------------|-----------|
| Mitty bud service | `a6810001-2b2c-4b1c-85ab-b4459cc0f550` | Primary service | |
| To bud | `a6810002-2b2c-4b1c-85ab-b4459cc0f550` | Write Without Response, Write | hub → bud |
| From bud | `a6810003-2b2c-4b1c-85ab-b4459cc0f550` | Notify | bud → hub |

* Each ATT value is exactly one frame, 20 to 64 bytes. Frames are never split or joined.
* The hub writes to **To bud** with Write Without Response when the bud supports it, and with Write otherwise.
* The hub turns on notifications for **From bud** by writing `0x0001` to its Client Characteristic Configuration descriptor (`0x2902`). The bud sends frames only after that.
* A 64-byte frame needs an ATT MTU of at least 67. The hub asks for 247 and disconnects if the bud allows less than 67. On an ESP32 with the Arduino BLE library, call `BLEDevice::setMTU(247)` before advertising.

## Component types

`DESCRIBE` names each component's type with a `u16` ID. The hub maps each type to a part in the demo household.

| Type ID | Part type | Member | Value | Hub part |
|--------:|-----------|-------:|-------|----------|
| `0x0001` | Soil moisture sensor | 1, moisture | `scaled`, thousandths of a percent | `fern-soil` |
| `0x0002` | Tank level sensor | 1, level | `scaled`, thousandths of a percent | `tank` |
| `0x0003` | Pump | 1, power | `bool`, `1` is on | `plant-pump` |

The bud picks its own component IDs. They only need to be unique on that bud and not `0`, which means the bud itself.

A bud with no tank sensor leaves out type `0x0002`. In that case, run the hub with `--demo-fixed-tank`.

## Connecting

1. The hub connects, sets the MTU, finds the service, and turns on notifications.
2. `→ HELLO`, then `→ DESCRIBE` for each component.
3. `← SYNC` with no items. The prototype has no rules on the bud yet.
4. `→ APPLIED` for the pump's current state, and `→ READING` for each sensor.
5. The hub shows the bud as online once `HELLO` arrives, and offline when the BLE link drops. It then reconnects every few seconds.

## Commands

* `COMMAND` sets the pump's power to on or off. It carries no duration, so the hub ends a timed run by sending off.
* The bud must stop the pump on its own after 30 seconds, and whenever the BLE link drops. This covers a lost off command.
* The hub resends a `COMMAND` without an `ACK` every second, with `retransmit` set, until the command expires. The hub never sends a command after its expiry.
* An `APPLIED` for the pump confirms the waiting `COMMAND` if it arrives after that command's `ACK`, or if its value matches the command, in case the `ACK` was lost. The hub fails the command if an `APPLIED` after the `ACK` doesn't match. Any other `APPLIED` is a change the bud made on its own, such as its 30-second stop.
* A `REFUSE` of a `COMMAND` fails that command, and the dashboard shows the reason.

## Readings

* A `READING` with a known value updates the part. An `unknown` reading is acknowledged but changes nothing, and the part becomes stale after 10 minutes without a known value.
* The prototype hub ignores the reading's age.

## Prototype shortcuts

These keep the prototype simple, and none of them are safe for a real home.

* **No BLE pairing or encryption.** The hub connects to the address it's given, and it doesn't check for a pairing window.
* **Shared tag key.** The hub and the bud use the same key, given to the hub as hex in the `MITTY_BUD_KEY` environment variable. The tag is the FNV-1a check from `hub/test/mock_hub_manager.h`. It is not a MAC.
* **Counters reset on each connection.** The hub forgets the bud's highest counter whenever it connects again, so a bud that doesn't store its counter in flash still works after a restart. The hub's own counter starts from the clock, so it keeps rising across hub restarts.
