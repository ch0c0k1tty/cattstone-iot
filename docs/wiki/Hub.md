# Hub

The hub stores the household's rules and serves the dashboard. It is the only route between a person's devices and the hardware (FR-5).

The hub software is not yet built. The prototype simulates it in the browser.

## Hardware

| ID | Requirement |
| --- | --- |
| HWI-1 | The hub must be a compact, low-power computer. It should run fanless from a standard 5 V USB supply. The design targets Raspberry Pi-class hardware. |
| | It must keep working with no internet connection and resume on its own after a power cut. |
| | It must provide a button that starts pairing and a status light for states such as ready and pairing. |
| HWI-5 | The hub should support an optional battery and report when it is running on one. Shutdown on battery must be orderly so that storage is not corrupted. |

The software is planned in C++ on a lightweight Linux system.

## Responsibilities

- Pair with buds and track whether each is connected.
- Receive readings and mark stale or missing ones as unknown.
- Decide Settings and keep alerts.
- Run the rules that act at a moment.
- Send each bud the rules for its own outputs, along with the values those outputs should take.
- Check rules as they are saved, and keep running the last household that passed.
- Store the household text and the history of readings.
- Serve the dashboard and an authenticated API with live updates.
- Keep a log of faults and of who changed what.

Buds decide their own outputs, as [Architecture](Architecture#the-tiers) sets out.

## Modules

| Module | Role |
| --- | --- |
| Dashboard API | Authenticates requests and pushes live updates |
| Bud manager | Pairs buds and exchanges messages with them |
| Automation engine | Evaluates rules and applies Safeguards to every command |
| Storage | Saves the household text and the history of readings |

The radio transport is kept apart from the automation engine, so a change of wireless technology would stay inside the bud manager. Each module can be tested alone.

## The household text

A household is one text file on the hub. It holds the hardware layout and the rules. Live values are not stored as data, because the hub computes them at each step.

### Example

```lisp
(automation water-fern
  (when r1
    (guard (every 30m)
           (< fern-soil.moisture 30))
    (keep plant-pump on for 10s))
  (never r2 plant-pump on
    (is tank.level low))
  (alert r3 "Refill the plant tank"
    (is tank.level low)))
(display water-fern "Water fern")
```

The keywords are placeholders, though the shape of each form is settled.

### Entities

| Entity | Key | Also holds |
| --- | --- | --- |
| Bud | symbol | Its sockets |
| Part | symbol | Its bud and socket, plus its type |
| Member | part and name | Its kind, which is one of reading, moment, control, or action. A reading has a unit and a staleness bound. A control has a usual value and a time limit for a person's command. |
| Automation | symbol | Its rules |
| Rule | automation and id, as in `water-fern/r2` | Its kind, and the condition or moment it acts on |
| Control | a member or a Setting | Its usual value and its list of rules, highest first |
| Situation | symbol | A condition |
| Setting | symbol | A range or named values, plus a usual value |
| Alert | id | Its text. The hub keeps its state. |

Members come from the part's type, which ships with the hub. Everything else in the table lives in the household text.

### Constraints

- Symbols are unique across the household and never change. People see display names, which they can change freely.
- A socket holds one part.
- A value must fit its member. A number stays within the member's range, and a named value is one the phrasebook lists.
- Unchanged rules produce identical text, so saving them again changes nothing.

The editor keeps a small store of its own for drafts and routines. Deleting all of it leaves every rule running as before.

## Design decisions

- **State in memory.** Current readings and rule states stay in memory. Only the rules affected by a changed reading or an expired timer are evaluated again.
- **Desired and reported values.** The hub tracks the value it asked an output to take apart from the value the bud reports. It retries an unconfirmed change within limits and records a fault if no confirmation arrives.
- **Restart.** Saved rules and their memory are restored. Readings start as unknown until heard again. A timed run that was interrupted does not restart.
- **Storage wear.** Writes are grouped, since flash storage wears out. Old readings and logs are purged automatically, and the user is warned when storage runs low. Security events are exempt from purging.
- **Faults.** A fault inside the hub restarts it from saved state while the buds keep running, and a notice says so.

## API

The dashboard talks to the hub over HTTP with JSON, and receives live updates over a WebSocket. Every request that reads private data or changes anything requires a signed-in session. Anyone can build their own dashboard against the same API.

The API and the bud message format are versioned so that an update does not break an existing setup.

The [OpenAPI draft](https://github.com/ch0c0k1tty/cattstone-iot/blob/main/docs/api/mitty-hub-openapi.yaml) lists the proposed endpoints.
