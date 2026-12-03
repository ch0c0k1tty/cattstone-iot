# Mitty Message Format (Draft)

Requirements:
* A shared, versioned format that identifies the **component**, **message type** and **value**
* Compact messages
* Readings sent with their age
* Acknowledged, idempotent messages with a counter that rejects duplicate and outdated ones
* Unknown is a value, never zero.

## Frame

* Maximum size: 64 bytes
* All integers in little-endian.
* Consists of a 12-byte header, a payload of 0 to 44 bytes, and an 8-byte authentication tag.

```
 0        1        2        3        4                8        10       11       12
+--------+--------+--------+--------+----------------+--------+--------+--------+---------+-------+
| version| type   | flags  | length | counter        | comp.  | member | value  | payload | tag   |
| u8     | u8     | u8     | u8     | u32            | u16    | u8     | type u8| 0..44 B | 8 B   |
+--------+--------+--------+--------+----------------+--------+--------+--------+---------+-------+
```

| Offset | Size | Field | Meaning |
|-------:|-----:|-------|---------|
| 0 | 1 | `version` | Format version. Starts at `1`. A receiver rejects any version it does not support. |
| 1 | 1 | `type` | Message type (see [Message types](#message-types)). |
| 2 | 1 | `flags` | See [Flags](#flags). |
| 3 | 1 | `length` | Payload length in bytes, 0 to 44. |
| 4 | 4 | `counter` | Sender's message counter (see [Counter and acknowledgement](#counter-and-acknowledgement)). |
| 8 | 2 | `component` | Component ID, unique within the household. `0` means the bud itself. |
| 10 | 1 | `member` | Which member of the component's type: a reading, moment or control. `0` when the message is not about a member. |
| 11 | 1 | `value_type` | How to read the payload (see [Value types](#value-types)). |
| 12 | `length` | `payload` | The value and any extra fields for this message type. |
| 12 + `length` | 8 | `tag` | Authentication tag over every preceding byte of the frame. |

Frame size is `12 + length + 8`, so the longest payload is 44 bytes.

### Flags

| Bit | Name | Meaning |
|----:|------|---------|
| 0 | `ack_required` | The receiver must send an `ACK` for this counter. |
| 1 | `retransmit` | This is a resend of an earlier frame with the same counter. |
| 2 | `from_hub` | Set by the hub, clear for buds. Stops a reflected frame being taken as genuine. |
| 3–7 | reserved | Send as `0`, ignore on receipt. |

## Value types

`value_type` says how the value at the start of the payload is encoded.

| Code | Name | Payload encoding |
|-----:|------|------------------|
| 0 | `unknown` | No value bytes. Used for a reading that is unknown. Never sent as zero. |
| 1 | `bool` | `u8`, `0` or `1`. |
| 2 | `named` | `u8` index into the member's list of named values (such as `low`, `ok`). |
| 3 | `int` | `i32`. |
| 4 | `scaled` | `i32` in thousandths of the member's unit, so `23.5` is `23500`. Avoids floating point on small microcontrollers. |

A value must match its member: a number is within the member's range and unit, and a named value is one that the component type lists. A receiver rejects anything else.

## Message types

| Code | Name | Direction | Payload after the value |
|-----:|------|-----------|-------------------------|
| `0x01` | `HELLO` | bud → hub | Sent after pairing and on every reconnect. Value: none. Extra: `u16` firmware version, `u8` number of sockets. |
| `0x02` | `DESCRIBE` | bud → hub | One component: `u8` socket, `u16` component type ID. Lets the hub list the bud's parts. |
| `0x10` | `READING` | bud → hub | `u32` age in milliseconds, then the value. |
| `0x11` | `MOMENT` | bud → hub | `u32` age in milliseconds. A button press or other instant. No value. |
| `0x20` | `COMMAND` | hub → bud | The desired value for a control. For a timed run, the value is followed by a `u16` run time in seconds, and the bud's own timer ends the run. |
| `0x21` | `APPLIED` | bud → hub | The value the bud has driven the hardware to. |
| `0x22` | `SYNC` | hub → bud | Sent after a reconnect: the rules and Settings the bud needs. Value: none. Extra: `u8` item count, then items of `u8` member and a value. Hub-dependent inputs stay unknown on the bud until this arrives. |
| `0x30` | `ACK` | both | `u32` counter of the message being acknowledged. |
| `0x31` | `REFUSE` | both | `u32` counter of the message refused, then `u8` reason (see [Refusal reasons](#refusal-reasons)). |
| `0x40` | `FAULT` | bud → hub | `u8` fault code, then optional detail. |

Notes:

* **Age on readings.** `READING` carries how long ago the bud took the value. The hub uses this with the member's staleness bound. A reading past its bound becomes unknown, never an error.
* **Requested versus confirmed.** `COMMAND` is the hub's desired state. `APPLIED` is sent only after the bud has driven the hardware. The hub keeps the two apart, retries an unconfirmed `COMMAND` within its configured limits and records a fault if no `APPLIED` arrives.
* **Unknown.** A bud that cannot vouch for a reading sends `READING` with `value_type = unknown`.

### Refusal reasons

| Code | Meaning |
|-----:|---------|
| 1 | Unsupported version. |
| 2 | Unknown component or member. |
| 3 | Value out of range or the wrong type for the member. |
| 4 | Blocked by a Safeguard or time limit enforced on the bud. |
| 5 | Component is silent. |
| 6 | Counter is a duplicate or out of date. |
| 7 | Malformed frame (bad length). |

A frame that fails authentication gets no reply at all.

## Counter and acknowledgement

* Each sender keeps its own `u32` counter, increased by 1 for every new message. A resend keeps its counter and sets `retransmit`.
* A receiver remembers the highest counter it has acted on for each sender. It acts only on a counter higher than that. A repeat is acknowledged again but not acted on twice, and an older counter is refused with reason 6.
* A sender sets `ack_required` on `COMMAND`, `APPLIED` and `FAULT`, and resends until it gets an `ACK` or `REFUSE`. `READING` may leave it clear because the next reading replaces a lost one.
* The bud stores its counter state in flash periodically, not on every message. After a restart it resumes from the stored value plus a safety gap, so it never reuses a counter.

## Security

* BLE pairing is encrypted and bonded, and each bud has its own keys. The `tag` is an extra application-level check made with the bud's key.
* A receiver drops any frame whose tag fails, and any frame whose counter it has already acted on.
* Messages are checked before they are acted on: version, `length`, total size of at most 64 bytes, then component, member and value range.

## Example

A bud with soil sensor component `0x0004` reports moisture 23.5 that was read 2 seconds ago (counter 41, member 1):

```
01                       \\ version     = 1
10                       \\ type        = READING
00                       \\ flags       = (none)
08                       \\ length      = 8 (4 age + 4 value)
29 00 00 00              \\ counter     = 41
04 00                    \\ component   = 4
01                       \\ member      = 1 (moisture)
04                       \\ value_type  = scaled
D0 07 00 00              \\ age         = 2000 ms
CC 5B 00 00              \\ value       = 23500
xx xx xx xx xx xx xx xx  \\ tag
```

Total frame size: 12 + 8 + 8 = 28 bytes.

## Mapping to relative class diagrams

These come from the hub and bud class diagrams (design document 5.2.3 and 5.3.3).

| Class | Side | Role in this format |
|-------|------|---------------------|
| `MessageCodec` | bud (shared with hub) | Holds `version`. `encode(component, type, value) : Message` builds a frame. `decode(bytes) : Message` parses one and rejects malformed, oversized and out-of-range frames. |
| `SecurityStore` | bud | Holds `budKey` and `bondedHub`. `verifyAndDecrypt(bytes) : bytes` checks the `tag`. |
| `ReplayFilter` | bud | `accept(counter) : bool` applies the counter rule. `nextCounter() : int` gives the next outgoing counter. |
| `HubManager` | bud | `pairHub(request)`, `sendReading(reading)`, `receiveCommand()`, `isHubReachable() : bool`. Sends and receives frames. |
| `BudManager` | hub | `pairBud(request)`, `receiveReading()`, `sendCommand(command)`. The hub-side end of every flow below, and the class a simulated transport plugs into. |
| `OutputController` | bud | `request(output, value, source) : Response` handles a `COMMAND`. It produces `APPLIED` or `REFUSE`. |
| `ReadingCache` | bud | `ageOf(member) : Duration` supplies the age sent in `READING`. |

A `Message` is the decoded form of a frame: component, type, value, plus the header fields.

## Flows for testing a simulated bud transport

These are the bud-to-hub exchanges from the sequence diagrams (design document 5.2.4 and 5.3.4). A simulated bud sits behind `BudManager` in place of a real BLE link, and the hub is the system under test. A test drives the simulated bud, then checks what the hub sends back and what it records. `→` is bud to hub and `←` is hub to bud.

### Pairing

Pairing and bonding happen at the BLE layer, so the simulator stands in for them with a paired state. After it:

1. `→ HELLO` (component `0`).
2. `→ DESCRIBE`, one per component. The hub lists each as a part. Until the bud is described, the hub knows no parts for it.
3. `← SYNC`, so the bud has its rules and Settings.

If the pairing window is closed or the user declines, the hub ignores the request and the bud stays unpaired. It must send no reply and create no bud entry. The simulator needs a way to attempt pairing while the window is closed.

### Reading

1. `→ READING` with its age and the value. `ack_required` is optional for readings (see Counter and acknowledgement). The checks below assume it is set.
2. `← ACK` with the counter, if `ack_required` was set.
3. The hub saves the reading, evaluates rules and safety limits, and updates the dashboard.

Checks: the hub marks the reading unknown once the age exceeds the member's staleness bound. It also handles `value_type = unknown`. If `ack_required` was set and no `ACK` arrives, the bud resends the same counter with `retransmit`, and the hub saves the reading once.

### Command

1. The hub checks access and limits. If a Safeguard blocks the command, it is refused to the dashboard and never sent.
2. `← COMMAND`, `ack_required` set. The hub shows the output as pending.
3. `→ ACK`, then `→ APPLIED` with the value the bud drove.
4. The hub shows the reported state.

Alternative: the bud answers `→ REFUSE` with a reason (3, 4, 5 or 6) and the hub explains the refusal. The hub's desired state and the bud's reported state stay separate. With no `APPLIED` the hub retries within its limits, then records a fault.

### Rejected frames

| Frame | Expected result |
|-------|-----------------|
| Counter already seen | Acknowledged again, not acted on twice. |
| Counter lower than the highest seen | `REFUSE` with reason 6. |
| Bad `tag` | Dropped with no reply. |
| Unsupported `version` | `REFUSE` with reason 1. |
| `length` over 44 or total over 64 bytes | `REFUSE` with reason 7. |
| Unknown component or member | `REFUSE` with reason 2. |
| Value out of range | `REFUSE` with reason 3. |

### Losing and regaining the bud

1. The hub gets no frame within the bud's timeout. It marks the bud's readings unknown and records the loss. Commands to its parts are refused with reason 5 or not sent.
2. The bud reconnects: `→ HELLO`, then `→ READING` and `→ APPLIED` for current state.
3. `← SYNC`.

A bud restart (a reset) must also be tested: it comes back with all outputs at their usual values and readings unknown until heard again.

### Simulator controls

The simulated bud needs to be able to: pair with the window open or closed; describe any set of components; send readings with a chosen age and value, including unknown; drop, delay, duplicate and reorder frames; corrupt a `tag`, `version` or `length`; refuse a command with a chosen reason; withhold `APPLIED`; and disconnect and reconnect.
