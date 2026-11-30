# Dashboard

The sentence on screen is the rule. The dashboard runs today in the [live prototype](https://mitty-mockup.vercel.app/), built with React and TypeScript.

## Screens

Both screens share a header with the two tabs and the hub's status.

| Screen | Layout | Purpose |
| --- | --- | --- |
| **Automations** | A sidebar of routines and their automations, beside a page of rule cards | Writing and editing rules |
| **Parts** | A status line for the hub and buds, then one panel of strips per routine on a shared clock | Watching every reading and control, live or in the past |

A third screen, an at-a-glance home view for alerts and on-screen buttons, is still to be designed.

![Wireframes of the Automations and Parts screens](https://raw.githubusercontent.com/ch0c0k1tty/cattstone-iot/main/docs/images/wireframes.png)

A **routine** groups parts and automations on screen, under a name such as "Balcony garden".

## Building a rule

Each rule is one sentence on a card, built by filling gaps.

1. The person picks an opening, either "While" for a rule that holds over time or "When" for one that acts at a moment.
2. The sentence appears with a gap for each piece still missing.
3. Each gap opens a menu that lists only what fits there, phrased as it will read in the finished sentence and shown with its live value.
4. Once no gap remains, the rule can be saved.

Because a gap offers only valid choices, a finished draft is always a valid rule. Drafts stay in the editor until saved.

The fixed words of each kind of rule come from a **template**. Words for a part type, such as "run" and "running" for a pump, come from its **phrasebook**. Names are the person's own. The interface is English only for now, and since templates are per language, a translation would need no code change.

## Saving

```mermaid
sequenceDiagram
    actor Person
    Person->>Dashboard: Save
    Dashboard->>Hub: household text
    Hub->>Hub: check and compile
    opt two rules disagree on one control
        Hub-->>Dashboard: which rule wins?
        Dashboard-->>Person: question on the card
        Person->>Dashboard: picks the winner
        Dashboard->>Hub: the control's new list
    end
    Hub-->>Dashboard: saved, the rules run
    Dashboard-->>Person: cards show the saved sentences
```

The hub runs nothing new until its checks pass and every disagreement is settled. Errors and warnings appear on the cards they concern. [How Rules Work](How-Rules-Work#what-is-checked-on-save) lists the checks.

## Sending a command

A person can change a control from the Parts screen. The dashboard sends the command to the hub, which forwards it to the device that owns the control. That device takes the command or refuses it, and the dashboard shows the new value or the reason for the refusal.

When a Safeguard such as "While *Tank* level is low, never let *Plant pump* run" blocks a command, the screen names the rule.

## Usability decisions

| Concern | How the design meets it |
| --- | --- |
| Newcomers cannot write syntax | Rules are built by clicking gaps |
| A sentence must not mislead | Two rules that behave differently never read the same |
| Who said what | A value a person set never looks like one a sensor reported, because each source of words has its own typeface |
| What can be changed | Everything editable is marked at rest |
| Hardware fails | A silent part reads "unknown" and turns amber, and a banner names what runs without it. Each bud shows what it will do if the hub goes offline. |
| Nothing stops silently | Deleting something in use first says what will stop and what each control will do instead |
| Keyboard and screen readers | Tab moves between gaps, Enter opens and picks, arrow keys move, and Escape closes |

Every screen has a state for a silent part and for an offline hub.

## Messages

Every message is built from templates and appears on the card or control it concerns. It names the cause and, where one exists, the fix.

| Cause | Level | Example |
| --- | --- | --- |
| A rule refers to a missing part | Error | "*Basil valve* is no longer in the household." |
| A rule depends on itself | Error | "This rule sets *Plant pump* from its own value." |
| Safeguards leave no option | Error | "These Safeguards rule out every option for *Plant pump*." |
| A gap is left | Error | "Fill in every gap before saving." |
| Two rules disagree | Question | "Conflicts with 'Keep *Fern light* off.' Which should win?" |
| A trigger sits on a bare threshold | Warning | "Readings near this value could trigger it over and over. Add 'for at least'." |
| A command is refused | Response | "Can't open *Basil valve* now: it has stopped reporting." |

Errors and unanswered questions block saving.

## Open work

- The layout targets desktop and tablet. A phone layout is not designed yet, and UR-2 requires one.
- The home screen is not designed yet.
- Tools for modders may be added behind a setting that is off by default. Candidates are a text shell for individual parts and a view of raw stored readings. Any command they send stays bound by Safeguards.
