# Mitty

Mitty is a local-first home automation system. People plug off-the-shelf sensors and outputs into small wireless devices called buds, then write rules as plain sentences in a browser dashboard. None of it needs an internet connection.

The [README](https://github.com/ch0c0k1tty/cattstone-iot#readme) introduces the project, and [CONTRIBUTING.md](https://github.com/ch0c0k1tty/cattstone-iot/blob/main/CONTRIBUTING.md) covers branch and commit conventions.

## Status

The MVP is due by June 2027. The rule model and the dashboard run today as a [live prototype](https://mitty-mockup.vercel.app/) against a simulated hub. The hub software and the bud firmware are not yet built.

## Pages

| Page | Read it for |
| --- | --- |
| [Requirements](Requirements) | What Mitty must do, and for whom |
| [Architecture](Architecture) | The hardware tiers and what passes between them |
| [How Rules Work](How-Rules-Work) | How rules and commands behave, including when a reading is unknown |
| [Dashboard](Dashboard) | The two screens and how a rule is built and saved |
| [Hub](Hub) | The hub's duties and the data it stores |
| [Buds and Parts](Buds-and-Parts) | Bud firmware, part types, pairing, and power |
| [Security](Security) | Access control and the threat model |
| [Testing and Releases](Testing-and-Releases) | Test levels, environments, CI, and versioning |
| [Glossary](Glossary) | Every term the other pages use |

The other pages assume Architecture and How Rules Work.

## Elsewhere

- [Live prototype](https://mitty-mockup.vercel.app/)
- [Hub API draft](https://github.com/ch0c0k1tty/cattstone-iot/blob/main/docs/api/mitty-hub-openapi.yaml)
- [Project board](https://github.com/users/ch0c0k1tty/projects/1)
- [Issue tracker](https://github.com/ch0c0k1tty/cattstone-iot/issues)
