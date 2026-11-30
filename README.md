# Mitty

An accessible, local-first home automation system.

Mitty is in development, with the MVP due by June 2027. Try the [live mockup](https://mitty-mockup.vercel.app/).

## Overview

Smart home platforms make you trade off convenience, privacy, flexibility and ease of use. Some depend on proprietary ecosystems and cloud services. Others can be customized endlessly but are hard to set up. Mitty is an open alternative for people who want reliable automation without that setup, and for people who want to build and extend their own.

- **Local and private.** Mitty needs no internet connection for setup, monitoring or automation. All data stays on the hub in your home.
- **Accessible.** You write rules as plain sentences, and Mitty always explains why something happened. The dashboard targets WCAG 2.2 Level AA.
- **Affordable.** Mitty uses common, low-cost hardware, and you can reuse sensors and parts you already own. Any unit of a part type can replace another without changing your rules.

## How it works

```mermaid
flowchart TB
    browser["<b>Dashboard</b><br/>in a browser on the home network"]
    hub["<b>Hub</b><br/>stores and runs the rules,<br/>serves the dashboard"]
    bud1["<b>Bud</b><br/>near a plant"]
    bud2["<b>Bud</b><br/>near equipment it controls"]
    sensors["Sensors"]
    actors["Pumps, valves, lights, fans"]

    browser <-- "HTTP and WebSocket" --> hub
    hub <-- "Bluetooth Low Energy" --> bud1
    hub <-- "Bluetooth Low Energy" --> bud2
    bud1 --- sensors
    bud2 --- actors
```

Parts plug into buds, and buds talk to the hub over Bluetooth Low Energy. The hub stores and runs the household's rules and serves the dashboard to any browser on the home network. Each tier keeps working sensibly when the one above it goes quiet.

## Components

### Dashboard

The dashboard is Mitty's user interface. The hub serves it to any modern browser on the home network, so there is nothing to install. It has two screens:

- **Automations**, where each rule reads as a sentence, such as "While Tank level is low, never let Plant pump run." You build a rule by filling its gaps from menus that offer only what fits there. When you save, Mitty flags any problems on the rules involved and asks which rule should win wherever two disagree.
- **Parts**, which shows every reading and control live on one shared timeline. It names any part that has gone silent and what can't run without it, and it shows what each bud will do if the hub goes offline.

### Hub

The hub is a small, always-on computer on the home network that runs from a standard USB power supply. It pairs with buds, receives their readings, stores the household's rules, settings and history, runs the rules, and serves the dashboard and its API. The hub is the only route between your devices and the hardware, so all access control sits in one place.

### Buds and parts

A bud is a small battery- or USB-powered microcontroller with sockets for parts. Parts are the sensors, actors and buttons that plug into a bud without soldering or wiring:

- **Sensors** for soil moisture, air temperature and humidity, and light level
- **Actors**, such as a water pump or valve, a grow light or a fan
- **Buttons** that start automations

Each bud runs the rules for its own outputs and enforces their safeguards, even when the hub is unreachable. A reading Mitty hasn't heard recently counts as unknown. When an output loses what it depends on, it falls back to its usual value, such as off or closed. Battery-powered buds sleep between readings.

## Mockup

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/mockup-automations-dark.png">
  <img alt="The Automations screen of the mockup, showing the three rules of the Water fern automation" src="docs/images/mockup-automations.png">
</picture>

<details>
<summary>Show in the other theme</summary>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/mockup-automations.png">
  <img alt="The Automations screen of the mockup, in the other theme" src="docs/images/mockup-automations-dark.png">
</picture>
</details>

The Automations screen lists the household's routines on the left and the rules of the selected automation on the right. In Water fern, a safeguard stops the pump while the tank is low, a schedule waters the fern when its soil is dry, and an alert asks for a refill. Below them, Add a rule offers a starting sentence for each kind of rule.

The [live mockup](https://mitty-mockup.vercel.app/) runs the real rule model against a simulated hub and a sample household of two buds, eleven parts and five automations. Its Simulator panel lets you change readings, press buttons, unplug parts, take the hub offline and move the clock.

## Tech stack

| Area | Technology |
| --- | --- |
| Dashboard | React, TypeScript, Vite, Tailwind CSS, shadcn/ui |
| Hub | C++17 and CMake, on a Raspberry Pi-class Linux computer |
| Hub API | HTTP and WebSocket with JSON ([OpenAPI draft](docs/api/mitty-hub-openapi.yaml)) |
| Buds | ESP32-class microcontrollers running Zephyr |
| Bud to hub | Bluetooth Low Energy, encrypted and bonded |

## Repositories

Mitty is open source and lives in two public repositories:

- **This repository** holds the source for the dashboard, hub and bud firmware, the internal documentation, and the bug tracker.
- **Community** (to be created) will hold the user documentation, release notes, and resources for modders. That includes the open part standard and API reference you need to make your own hardware work with Mitty.

## Project links

- [Project board](https://github.com/users/ch0c0k1tty/projects/1)
- Documents: [Functional Specifications](https://docs.google.com/document/d/1hRhzMk34AVrnLM9rXN4y00WUQHdEEoWXz_1VbcZZ7YQ/edit?usp=sharing), [Design Document](https://docs.google.com/document/d/1lzYyyDJ7No_QjC7fQJRYKRFx_E3lxT3QDqPlWhD_4Zs/edit?usp=sharing)
- Notion: [Home Page](https://app.notion.com/p/HomeBase-3ed0d6dc3a9780479cd5ee0eef1e064b?source=copy_link), [Sprints](https://app.notion.com/p/3ee0d6dc3a9780f1b27ff5db0b809e99?v=3ee0d6dc3a9780018fa0000c80876301&source=copy_link), [Agendas](https://app.notion.com/p/3ee0d6dc3a9780ff90dcecbf9d5adb81?v=3ee0d6dc3a9780268364000cbab5125e&source=copy_link), [Meeting Notes](https://app.notion.com/p/40f0d6dc3a978019ba42fa8e60fa3ffa?v=40f0d6dc3a97807eb3db000c28521419&source=copy_link)
- Figma: [Diagrams and Mockups](https://www.figma.com/design/Olfq8SPUuKXtMbtGMuIp2M/Mitty?node-id=0-1&t=jXblWUyRMUsfT85B-1)

## Contributing

Mitty is built by the CattStone team. The code is public, but this repository doesn't accept outside contributions. To report a bug, open an issue here. Team members, see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Mitty is licensed under the [Apache License 2.0](LICENSE).
