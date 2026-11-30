# Dashboard

The sentence on screen is the rule. The dashboard runs today in the [live prototype](https://mitty-mockup.vercel.app/), built with React and TypeScript.

## Screens

| Screen | Layout | Purpose |
| --- | --- | --- |
| **Automations** | A sidebar of routines and their automations, beside a page of rule cards | Writing and editing rules |
| **Parts** | A status line for the hub and buds, then one panel of strips per routine on a shared clock | Watching every reading and control, live or in the past |

A **routine** groups parts and automations on screen, under a name such as "Balcony garden".

![Wireframes of the Automations and Parts screens](https://raw.githubusercontent.com/ch0c0k1tty/cattstone-iot/main/docs/images/wireframes.png)

## Building a rule

Each rule is one sentence on a card, built by filling gaps.

1. The person picks an opening, either `While` for a rule that holds over time or `When` for one that acts at a moment.
2. The sentence appears with a gap for each piece still missing.
3. Each gap opens a menu of what fits there, phrased as it will read in the finished sentence and shown with its live value.
4. Once no gap remains, the rule can be saved.

A gap offers only valid choices, so a finished draft is always a valid rule.

The fixed words of each kind of rule come from a **template**. Words for a part type, such as `run` and `running` for a pump, come from its **phrasebook**. The interface is English only for now. Templates are per language, so a translation would need no code change.

## Saving

```mermaid
sequenceDiagram
    actor Person
    Person->>Dashboard: Save
    Dashboard->>Hub: household text
    Hub->>Hub: check and compile
    opt two rules disagree
        Hub-->>Dashboard: which rule wins?
        Dashboard-->>Person: question on the card
        Person->>Dashboard: picks the winner
        Dashboard->>Hub: the control's new list
    end
    Hub-->>Dashboard: saved, the rules run
    Dashboard-->>Person: cards show the saved sentences
```

The hub runs nothing new until its [checks](How-Rules-Work#what-is-checked-on-save) pass and every disagreement is settled. Errors and warnings appear on the cards they concern.

## Sending a command

A person changes a control from the Parts screen. The hub forwards the command to the device that owns the control, and the dashboard shows either the new value or the reason it was refused. A refusal by a Safeguard names the rule.

## Usability decisions

| Concern | How the design meets it |
| --- | --- |
| Newcomers cannot write syntax | Rules are built by clicking gaps |
| A sentence must not mislead | Two rules that behave differently never read the same |
| Who said what | Each source of words has its own typeface, so a value a person set never looks like one a sensor reported |
| What can be changed | Everything editable is marked at rest |
| Hardware fails | A silent part reads "unknown" and turns amber, and a banner names what runs without it. Each bud shows what it will do if the hub goes offline. |
| Nothing stops silently | Deleting something in use first says what will stop and what each control will do instead |
| Keyboard and screen readers | Tab moves between gaps, Enter opens and picks, arrow keys move, and Escape closes |

## Messages

Every message is built from templates and appears on the card or control it concerns. It names the cause and, where one exists, the fix. Errors and unanswered questions block saving.

| Cause | Level | Example |
| --- | --- | --- |
| A rule refers to a missing part | Error | "*Basil valve* is no longer in the household." |
| A rule depends on itself | Error | "This rule sets *Plant pump* from its own value." |
| Safeguards leave no option | Error | "These Safeguards rule out every option for *Plant pump*." |
| A gap is left | Error | "Fill in every gap before saving." |
| Two rules disagree | Question | "Conflicts with `Keep Fern light off.` Which should win?" |
| A trigger sits on a bare threshold | Warning | "Readings near this value could trigger it over and over. Add `for at least`." |
| A command is refused | Response | "Can't open *Basil valve* now: it has stopped reporting." |

## Code layers

Each layer depends only on the ones above it in this table. Paths are relative to the prototype's source.

| Layer | Path | Role |
| --- | --- | --- |
| Model | `src/model/` | The text form, the rule tree, part types with their phrasebooks, and the household |
| Hub | `src/hub/` | The simulated hub's step engine, which also runs save-time checks and evaluations |
| Renderer | `src/render/` | Templates and phrasebooks that turn a rule tree into tokens |
| Editor | `src/editor/` | Drafts, which are rule trees with gaps |
| UI | `ui/` | React screens laid out from tokens, plus the store that holds dashboard state |

The first three layers contain no UI code.

## Open work

- A phone layout. The current one targets desktop and tablet, and UR-2 requires a phone layout too.
- A home screen that shows alerts and on-screen buttons at a glance.
- Tools for modders, behind a setting that is off by default. Candidates are a text shell for individual parts and a view of raw stored readings. Their commands would stay bound by Safeguards.
