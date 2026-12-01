# Mitty

Mitty is a local-first home automation system. People plug off-the-shelf sensors and outputs into small wireless devices called buds, then write rules as plain sentences in a browser dashboard.

The [README](https://github.com/ch0c0k1tty/cattstone-iot#readme) introduces the project, and [CONTRIBUTING.md](https://github.com/ch0c0k1tty/cattstone-iot/blob/main/CONTRIBUTING.md) covers branch and commit conventions.

## Status

The MVP is due by June 2027.

| Piece | State |
| --- | --- |
| Dashboard | A [React app](https://github.com/ch0c0k1tty/cattstone-iot/tree/main/frontend/mitty-dashboard) with the Parts screen built. The rule editor exists so far only in the [live mockup](https://mitty-mockup.vercel.app/). |
| Hub | A [C++ prototype](https://github.com/ch0c0k1tty/cattstone-iot/tree/main/hub) that runs one watering setup against a simulated bud |
| Bud firmware | Not started |

## Pages

Start with Architecture and How Rules Work. The other pages assume both.

| Page | Covers |
| --- | --- |
| [Requirements](Requirements) | What Mitty must do, and for whom |
| [Architecture](Architecture) | The tiers and what passes between them |
| [How Rules Work](How-Rules-Work) | How rules and commands behave, including when a reading is unknown |
| [Dashboard](Dashboard) | The screens and the rule editor |
| [Hub](Hub) | The hub's duties and the data it stores |
| [Buds and Parts](Buds-and-Parts) | Bud firmware, part types, pairing, and power |
| [Security](Security) | Access control and the threat model |
| [Testing and Releases](Testing-and-Releases) | Test levels, environments, CI, and versioning |
| [Glossary](Glossary) | Terms the other pages use |

## Elsewhere

- [Hub API draft](https://github.com/ch0c0k1tty/cattstone-iot/blob/main/docs/api/mitty-hub-openapi.yaml)
- [Project board](https://github.com/users/ch0c0k1tty/projects/1)
- [Issue tracker](https://github.com/ch0c0k1tty/cattstone-iot/issues)
