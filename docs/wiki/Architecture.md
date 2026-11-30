# Architecture

Mitty has three tiers of hardware and one dashboard. Parts plug into buds, and buds talk to the hub over radio. The hub stores the household's rules and serves the dashboard to a browser on the home network.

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
| [Hub](Hub) | A small, always-on computer on the home network | Settings and alerts, plus the rules that act at a moment |
| [Bud](Buds-and-Parts) | A battery- or USB-powered microcontroller with sockets | The outputs of the parts plugged into it |
| [Part](Buds-and-Parts) | Off-the-shelf hardware, such as a sensor or a pump, in a case with a shared plug | Nothing. It reports readings or acts on commands. |

The dashboard reaches hardware only through the hub, and buds never talk to each other. Access control therefore sits in one place.

## What crosses each boundary

| Boundary | Transport | Carries |
| --- | --- | --- |
| Dashboard and hub | HTTP and WebSocket on the home network, with JSON | The household text in both directions. Live state from the hub. Commands and evaluation requests from the dashboard. |
| Hub and bud | Bluetooth Low Energy, encrypted and bonded | Readings with their age and button presses from the bud. Commands and the bud's share of the rules from the hub. |
| Bud and part | A keyed socket | Readings from sensors. Output values to pumps and valves. |

**Household text** is the single file that holds the rules and the hardware layout. **Live state** is each reading with its age, plus each control's value and the rule that decided it. An **evaluation** runs the rules on current inputs with no effect, so the dashboard can show what would happen.

## When a tier goes quiet

- A reading that has not arrived within its staleness bound becomes unknown.
- A bud that loses the hub keeps running the rules it can still evaluate from its own parts. Anything it learned through the hub, such as the clock or a Setting, becomes unknown to it.
- A control whose rules no longer apply falls back to its usual value, such as off for a pump or closed for a valve.
- Safeguards stay in force.

[How Rules Work](How-Rules-Work) covers each case in detail.

## Deployment

One hub joins the home network and stays powered on. Buds sit near the plants and equipment they serve, within radio range of the hub. The dashboard is reachable from any browser on the same network at a local name such as `mitty.local`.

The hub keeps its system files apart from user data, which makes updates and recovery simpler. Saved rules survive a restart. Buds reconnect on their own, and one that stays missing shows as offline.

## Dashboard code layers

The dashboard code is split so that behavior and wording never mix with screens. Each layer depends only on the ones above it in this table.

| Layer | Path | Role |
| --- | --- | --- |
| Model | `src/model/` | The text form, the rule tree, part types with their phrasebooks, and the household |
| Hub | `src/hub/` | The step engine, which also runs save-time checks and evaluations |
| Renderer | `src/render/` | Templates and phrasebooks that turn a rule tree into tokens |
| Editor | `src/editor/` | Drafts, which are rule trees with gaps |
| UI | `ui/` | React screens laid out from tokens, plus the store that holds dashboard state |

The first three layers contain no UI code, so the hub can share them with the dashboard. The hub needs the renderer too, because notifications use the same sentences as the editor.

## The prototype

The [live prototype](https://mitty-mockup.vercel.app/) runs the dashboard and a simulated hub together in the browser. The real system splits them at the dashboard-to-hub boundary, and nothing on the dashboard side of that boundary changes.
