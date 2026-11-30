# Buds and Parts

A bud is a microcontroller with sockets for parts. It reports readings to the hub over Bluetooth Low Energy and decides its own outputs.

The bud firmware is not yet built. The target is an ESP32-class microcontroller running Zephyr.

## What a bud does

- Pairs with one hub and reconnects after losing signal or power.
- Reads its sensors on a schedule or when a value changes, and sends each reading with its age.
- Receives commands from the hub and drives its outputs.
- Reports an output as changed only after driving the hardware, so the dashboard can tell a requested change from a confirmed one.
- Runs the rules it can evaluate from its own readings.
- Enforces Safeguards, hardware Limits, time limits, and usual values on its outputs.
- Describes its sockets and parts to the hub.
- Verifies a firmware signature before accepting an update.

A bud accepts connections only from its paired hub. It stores only the rules it needs to run, and it ignores any message it cannot authenticate or has already acted on.

## Parts and types

A part is off-the-shelf hardware, such as a sensor or a pump, in a case with a shared plug. It identifies itself when plugged in.

Every part has a **type**, such as "soil sensor" or "valve". A type defines its **members**, and each member is one of four kinds.

| Kind | What it is | Example |
| --- | --- | --- |
| Reading | A value the part reports | Soil moisture in percent |
| Moment | Something that happens at an instant | A button press |
| Control | A value Mitty decides | A pump that is on or off |
| Action | A one-time effect | A beep |

A type also carries a **phrasebook**, which holds the words the dashboard uses for it. Any unit of a type can replace another without the rules changing (FR-1). A type may define optional members, and a part may offer extensions beyond its type (FR-10).

Drivers come from Zephyr's open-source driver library.

### Supported parts

| ID | Requirement |
| --- | --- |
| HWI-3 | Mitty must support sensors for soil moisture, light level, air temperature, and humidity. Soil moisture sensors should be capacitive, since resistive ones corrode. |
| HWI-4 | Mitty must support a water pump or valve. It may support a grow light and a fan. Every output must default to off or closed when it loses power or its bud resets. |
| HWI-6 | Each bud should expose a documented, keyed connector so that a part cannot be plugged in wrong. Voltage levels must be documented and protected against a bad connection. |
| HWI-7 | Units placed near plants should resist water and humidity. |

Sensors should connect through common interfaces such as analog input, I²C, 1-Wire, and digital GPIO, so that people can reuse hardware they own.

## Pairing

1. A person starts pairing with the hub's button or from the dashboard, which opens a short window.
2. The person powers on the bud, and it advertises a name that starts with "Mitty".
3. The hub requests an encrypted pairing and shows a code. The bud shows the same code.
4. The person approves.
5. The hub and bud bond, and the hub gives the bud a key of its own.
6. The bud describes its sockets and parts, and it appears in the dashboard.

If the window closes or the person declines, the hub ignores the request and the bud stays unpaired.

## Messages

| Property | Detail |
| --- | --- |
| Roles | The hub is the Bluetooth central and each bud is a peripheral |
| Format | Compact and versioned. Each message names a part and carries a typed value. |
| Age | Every reading carries how long ago it was taken |
| Delivery | The bud resends until the hub acknowledges, and each side acts on a message once |
| Replay protection | A counter on each message rejects duplicates and outdated commands |

## Handling a command

1. The bud authenticates the message and checks its counter.
2. It checks the requested value against its Safeguards and Limits.
3. If a rule blocks the value, the bud refuses and names the reason.
4. Otherwise it drives the output and reports the result.
5. If the command has a time limit, the bud starts counting.

## Losing the hub

- Everything it learned through the hub becomes unknown. That includes the clock and every Setting.
- It keeps running the rules that depend only on its own readings.
- A control with no usable rule returns to its usual value.
- Time limits on running outputs still apply.
- It keeps trying to reconnect. On success it reports its outputs and readings, and the hub sends back the current rules.

A leak sensor and a shut-off valve on the same bud will therefore still close the valve with the hub unplugged.

After a restart, a bud restores its saved state and sets every output to its usual value. It treats every reading as unknown until it hears that reading again.

## Power

- Battery-powered buds must run for at least 7 days (PR-2).
- A sensor is powered only while it is being read.
- A bud with only sensors sleeps between readings. A bud with outputs stays awake for commands and safety checks.
- A bud sends a reading when the value changes enough or when its schedule comes due.

## Stored state

A bud has little memory and flash. It keeps its keys, its bond with the hub, its share of the rules, its usual values, and the message counter. It writes to flash periodically.
