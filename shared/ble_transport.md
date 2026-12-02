# Mitty BLE Transport (Prototype)

How the frames in [message_format.md](message_format.md) travel over Bluetooth Low Energy between the hub and a bud. The bud side is `buds/src/ble/bud_link.*`, and the hub side is `hub/src/att_client.*`, `hub/src/ble_linux.*` and `hub/src/bud_session.*`.

## Roles

* The hub is the BLE central and GATT client. The bud is the peripheral and GATT server.
* The bud advertises a name that starts with `Mitty`, and the Mitty bud service UUID.
* The hub connects to one bud at a time, by its Bluetooth address.

## GATT layout

| Item | UUID | Properties |
|------|------|------------|
| Mitty bud service | `6d697474-7900-4000-8000-000000000001` | Primary service |
| Frame | `6d697474-7900-4000-8000-000000000002` | Write, Notify |

* One characteristic carries frames both ways. The hub writes a frame to it, and the bud notifies a frame on it.
* Each ATT value is exactly one frame, 20 to 64 bytes. Frames are never split or joined.
* The hub uses Write Without Response when the characteristic offers it, and Write otherwise.
* The hub turns on notifications by writing `0x0001` to the characteristic's Client Characteristic Configuration descriptor (`0x2902`).
* A 64-byte frame needs an ATT MTU of at least 67. The hub asks for 247 and disconnects if the bud allows less than 67.

## Security

* The link is encrypted. The bud asks for security as soon as the hub connects, bonds, and uses Just Works pairing for now. Writes to the frame characteristic need encryption.
* The bud sends nothing until the link is encrypted, the hub has turned on notifications, and the MTU is at least 67.
* The frame `tag` is HMAC-SHA256 over every preceding byte of the frame, keyed with the bud's 16-byte key, cut to its first 8 bytes. The hub takes the key as 32 hex digits in the `MITTY_BUD_KEY` environment variable.

## Component types

`DESCRIBE` names each component's type with a `u16` ID. The hub maps each type to a part in the demo household.

| Type ID | Part type | Member | Value | Hub part |
|--------:|-----------|-------:|-------|----------|
| `0x0001` | Soil moisture sensor | 1, moisture | `scaled`, thousandths of a percent | `fern-soil` |
| `0x0002` | Pump | 1, power | `bool`, `1` is on | `plant-pump` |

The bud picks its own component IDs. They only need to be unique on that bud and not `0`, which means the bud itself. The demo bud uses `0x0004` for the soil sensor and `0x0005` for the pump.

The demo bud has no tank sensor, so run the hub with `--demo-fixed-tank`.

## Connecting

1. The hub connects, sets the MTU, finds the service, and turns on notifications. Linux encrypts the link, pairing first if the two have no bond.
2. `HELLO` and one `DESCRIBE` for each component, from the bud.
3. `SYNC` with no items, from the hub. The prototype has no rules on the bud yet.
4. `APPLIED` whenever the pump changes, and `READING` for each sensor, from the bud.
5. The hub shows the bud as online once `HELLO` arrives, and offline when the BLE link drops. It then reconnects every few seconds.

## Commands

* `COMMAND` sets the pump's power. Its payload is the `bool` value, then, for on, a `u16` run time in seconds. The bud refuses an on without a run time, or one longer than its pump driver's 30-second limit.
* The bud's timer ends the run, so a run ends on time even if the hub is gone. The bud also stops the pump whenever the BLE link drops.
* The hub resends a `COMMAND` without an `ACK` every second, with `retransmit` set, until the command expires. The hub never sends a command after its expiry.
* An `APPLIED` for the pump confirms the waiting `COMMAND` if it arrives after that command's `ACK`, or if its value matches the command, in case the `ACK` was lost. The hub fails the command if an `APPLIED` after the `ACK` doesn't match. Any other `APPLIED` is a change the bud made on its own, such as its timer ending a run.
* A `REFUSE` of a `COMMAND` fails that command, and the dashboard shows the reason.

## Readings

* A `READING` with a known value updates the part. An `unknown` reading is acknowledged but changes nothing, and the part becomes stale after 10 minutes without a known value.
* The prototype hub ignores the reading's age.

## Prototype shortcuts

These keep the prototype simple, and none of them are safe for a real home.

* **No pairing window.** The hub connects to the address it's given, and the bud accepts Just Works pairing from any hub.
* **A key in the source.** The demo bud's key is written in `buds/demo_bud/demo_bud.ino`, and the hub is given the same key.
* **The hub forgets the bud's counter on each connection.** The bud stores its counter in flash, but the hub starts afresh whenever it connects again. The hub's own counter starts from the clock, so it keeps rising across hub restarts.
