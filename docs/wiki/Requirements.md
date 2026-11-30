# Requirements

Requirements that constrain a single component sit on that component's page, such as the hardware interfaces on [Buds and Parts](Buds-and-Parts) and the security requirements on [Security](Security).

IDs match the functional specification.

## Scope

| In scope | Out of scope |
| --- | --- |
| The web dashboard | A mobile app |
| The hub | Manufacturing the hardware |
| Buds and the parts that plug into them | |
| Writing and running automations | |
| Signing in on the home network | |

## Who Mitty is for

A **builder** assembles parts and writes rules. A **modder** makes their own hardware work with Mitty.

| Persona | Background | Needs |
| --- | --- | --- |
| Bunny Radish, a tired college student | Experienced with electronics, short on time and money | To reuse the sensors and boards she already owns without running cables across her apartment |
| Seth Rurity, a data science expert | Willing to do advanced setup | Sensors across his whole property, with every reading kept private and on site |
| Granny Smith, an elder with a large garden | No technical experience and limited mobility | A way to water plants that she can set up herself |

## Functional requirements

| ID | Requirement | Details |
| --- | --- | --- |
| FR-1 | Users must be able to assemble parts into a working setup without soldering or wiring. | Parts plug into buds, and a user can link or unlink one at any time. Automations can be added and removed at any time. A part can be used in any automation, including a part that came in a kit. Any part can replace another of its type without the rules changing. |
| FR-2 | Users must be able to program their setup by writing rules, grouped into automations. | The dashboard provides a visual editor in which each rule reads as a sentence. Most rules describe a state to keep, or a value to rule out, while a condition holds. A rule that acts at a moment may be limited by a condition. Rules are stored in a text form equivalent to the editor, which users never need to read. Users must be able to export automations in a portable format, and should be able to import premade ones from a public library. |
| FR-4 | Users must be able to monitor and control their setup from a device on the home network, with no internet connection. | They can view readings from their parts and change how parts and rules are configured. |
| FR-5 | The hub must be the only route between user devices and parts. | All user access goes through one app. |
| FR-7 | The app must require authorization before giving access to a home. | Local access may require a four-digit PIN set on the hub. |
| FR-8 | Users must be able to see which parts each automation uses and which rules it holds. | The app should show what each automation does in plain language, and should keep an activity log of what each automation did and when. |
| FR-9 | Every control must declare a usual value, where it goes when nothing acts on it. | A part Mitty cannot hear counts as unknown. Rules that ask for something stop counting, and Safeguards stay in force. A bud keeps running the rules for its parts when it loses its hub. A part can declare hardware limits that no rule or person can override. |
| FR-10 | Parts must communicate with their bud through a library of standard types. | Each type defines the members any part must provide to fill it, independent of the hardware used. A type may define optional members, and a part may offer extensions beyond its type. |
| FR-11 | Modders must be able to make their own hardware compatible by implementing an existing type. | This should work through an open, documented standard and API. Generic types should cover hardware that no other type does. The modding layer should stay hidden from users unless they choose to see it. |

## Performance targets

| ID | Area | Target |
| --- | --- | --- |
| PR-1 | Responsiveness | A command from the dashboard should reach its hardware within 1 second. A sleeping bud acts on its next wake. |
| | | A new reading should appear in the dashboard within 2 seconds. |
| | | The dashboard should load within 3 seconds on the home network. |
| | | A rule set off by a sensor should start within 1 second. |
| PR-2 | Bud connections | The hub must hold at least 5 buds connected at once. |
| | | A disconnected bud should reconnect within 30 seconds. |
| | | Range should reach about 10 meters indoors through interior walls. |
| | | A battery-powered bud must run for at least 7 days, and should last for months. |
| PR-3 | Hub resources | The hub should be ready within 60 seconds of a cold boot. |
| | | Saved configuration must survive a power cut without corruption. |
| | | Old logs and readings must be purged automatically so storage never fills. |
| PR-4 | Users | The hub should serve at least 3 people using the app at once. |

## Usability

| ID | Requirement |
| --- | --- |
| UR-1 | The hardware and the software must be usable by a general audience that can read but is not necessarily technical. They should also appeal to that audience visually. |
| UR-2 | The dashboard must meet WCAG 2.2 Level AA. |
| UR-3 | Mitty should use plain words in place of jargon wherever an equivalent exists, and should use the [Glossary](Glossary) terms consistently. |

## User documentation

| ID | Requirement |
| --- | --- |
| UD-1 | Documentation must be published online. For builders it covers general use and troubleshooting. For modders it covers advanced setup and a reference for the API and the open part standard. It should be easy to reach from the app, and a hardware unit may carry a QR code that links to its own page. |
| UD-2 | Builders must be able to learn the app by exploring it. Documentation supplements a well-designed interface. |

## Constraints

- Mitty must work with no internet connection, from first setup onward.
- The design should favor common, low-cost parts so that the system stays affordable.
- The hub serves the dashboard itself, so users install nothing.
- The API and the part standard should be versioned so that an update does not break an existing setup.
- Third-party libraries must carry licenses that permit an open release.
- Documentation is written alongside each feature.
- Radio devices sold commercially need regional certification, such as FCC or CE approval.
