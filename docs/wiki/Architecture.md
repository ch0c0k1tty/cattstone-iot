# Architecture

```mermaid
flowchart TB
    browser["<b>Dashboard</b><br/>in a browser on the home network"]
    hub["<b>Hub</b><br/>stores the rules, serves the dashboard"]
    bud1["<b>Bud</b><br/>near a plant"]
    bud2["<b>Bud</b><br/>near equipment it controls"]
    sensors["Sensors and buttons"]
    outputs["Pumps, valves, lights, fans"]

    browser <-- "HTTP and WebSocket" --> hub
    hub <-- "Bluetooth Low Energy" --> bud1
    hub <-- "Bluetooth Low Energy" --> bud2
    bud1 --- sensors
    bud2 --- outputs
```

## The tiers

| Tier | What it is | What it decides |
| --- | --- | --- |
| [Dashboard](Dashboard) | A web app the hub serves | Nothing. It shows rules as sentences and sends a person's commands. |
| [Hub](Hub) | An always-on computer on the home network | Settings and alerts, plus the rules that act at a moment |
| [Bud](Buds-and-Parts) | A microcontroller with sockets, on battery or USB power | The outputs of the parts plugged into it |
| [Part](Buds-and-Parts) | Off-the-shelf hardware in a case with a shared plug | Nothing. It reports readings or acts on commands. |

The dashboard reaches hardware only through the hub, and buds never talk to each other, so access control sits in one place.

Because each bud decides its own outputs, losing the hub stops only the rules that need it. [Buds and Parts](Buds-and-Parts#losing-the-hub) covers that case.

## What crosses each boundary

| Boundary | Transport | Carries |
| --- | --- | --- |
| Dashboard and hub | HTTP and WebSocket with JSON | The household text in both directions. Live state from the hub. Commands and evaluation requests from the dashboard. |
| Hub and bud | Bluetooth Low Energy, encrypted and bonded | Readings and button presses from the bud. Commands and the bud's share of the rules from the hub. |
| Bud and part | A keyed socket | Readings from sensors. Output values to pumps and valves. |

- The **household text** is the one file that holds the rules and the hardware layout.
- **Live state** is every reading with its age, plus every control's value with the rule that decided it.
- An **evaluation** runs the rules on current inputs without acting, so the dashboard can show what would happen.

## Deployment

The dashboard is reachable from any browser on the home network at a local name such as `mitty.local`. Buds sit within radio range of the hub.

The hub keeps its system files apart from user data, which makes updates and recovery simpler.
