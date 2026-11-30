# How Rules Work

## Controls

A **control** is anything whose value Mitty decides. It is either a part's output, such as a pump, or a **Setting**, which is a value a person sets, such as Vacation mode. Every control has a **usual value**, where it sits when nothing acts on it, such as off for a pump.

Rules refer to parts by name, so swapping a broken sensor for another of its type changes no rule.

## Kinds of rules

A rule's first words say when it applies, and its verb says how firmly.

| Rule | Example | Effect |
| --- | --- | --- |
| **Keep** | While *Air is dirty*, keep *Fan* on. | Asks for a value while a condition holds. A person's command overrides it. |
| **Safeguard**, written with "never let" or "must" | While *Tank* level is low, never let *Plant pump* run. | Rules values out while a condition holds. It binds every command, a person's included. |
| **When**, also written with "Every" or "At" | Every 30 mins, run *Plant pump* for 10 secs, but only if *Soil is dry*. | Acts at a moment, for example by giving a command or by running something for a set time. |
| **Alert** | While *Tank* level is low, keep alert "Refill the tank" on. | Holds a message to the household while a condition holds. |

A **Limit** is a restriction that comes with a part's hardware. It behaves like a Safeguard that nobody can remove.

An **automation** is a named group of rules with no behavior of its own. A **Situation** is a condition with a name, such as "Soil is dry", that any rule can reuse.

## How a control's value is chosen

Each control has five layers. The lowest layer with something to say sets the value, and each layer above it can replace that value.

```mermaid
flowchart LR
  U["Usual value"] --> K["The deciding Keep rule"]
  K --> R["A rule's command"]
  R --> P["A person's command"]
  P --> S["Safeguards in force"]
  S --> V["The control's value"]
```

Safeguards come last and keep the result inside what they allow, moving it as little as possible. The principle throughout is that a control leaves its usual value only as far as its rules require.

## When two rules disagree

Each control keeps an ordered **list** of the rules that set it. Where two of them hold at once and ask for different values, the higher one wins.

- A narrower rule goes above a wider one automatically. Given "80 while occupied" and "30 while occupied and Movie", the Movie rule wins during a film.
- Otherwise Mitty asks once, as the second rule is saved, which rule should win when both apply. The answer is stored.
- The order of cards on screen and the age of a rule decide nothing.
- Rules that can never disagree have no order to show.

## Commands

A command is a request for a value from now on. A person gives one with a tap in the dashboard or a button on a bud, and a When rule can give one too.

Every command either takes effect as it is given or is refused with its reason. One that takes effect stands until a later word.

- A command that a Safeguard rules out is refused, and Mitty names the Safeguard. Nothing is stored, so nothing happens later when the Safeguard lifts.
- A command that is taken stands until another command arrives or the rules change their answer. Tap a lamp off while a rule holds it on, and it stays off until that rule next changes.
- A person's command sits above a rule's command.
- A person's command has a time limit, so a forgotten tap cannot silence the rules forever.
- A command to a part that has stopped reporting is refused.

## When Mitty doesn't know

Cheap sensors go quiet and radio links drop, so missing information is a normal state with defined behavior.

A reading that stops arriving is **silent**, and its value is **unknown**. Conditions therefore use three-valued logic. A Keep rule counts only where its condition is true, and a Safeguard counts unless its condition is false. Silence therefore never switches something on or lifts a Safeguard.

A rule can name silence as a fact, as in "but only if *Soil* is unknown". While a part is silent and a rule depends on it, Mitty raises a **notice** that names the part and what runs without it.

A person can **bypass** a Safeguard for a set time, for example while a tank float is stuck at "low". The bypass is shown while it lasts and ends on its own. It cannot touch a hardware Limit.

## Time and memory

Most rules have no memory. They hold exactly while their condition does, so they are correct again immediately after a restart.

A few constructs do remember, among them "for at least", "in the last", "At 07:00", and "Every 30 mins". They update their memory only on what is known.

- "When" on a condition fires once per real change, as the condition starts to hold. A blip through unknown and back does not fire it, and a restart does not either.
- "At 07:00" fires at most once per day, whatever happens to the clock.
- An event Mitty learns about late, such as a button press reported after an outage, is placed at the moment it happened.

## Alerts and notices

An **alert** is a message the household writes. A While rule holds it while a condition lasts, and a When rule can raise one with "alert me".

| State | Meaning |
| --- | --- |
| Clear | Nothing to show |
| Raised | It began. This is the only state that sends a notification. |
| Dismissed | Someone dismissed it while its cause remains |
| Snoozed | Someone silenced it for a set time |
| Resolved | It ended before anyone dismissed it |

A **notice** is an alert Mitty raises itself, for example about a silent part or a bypassed Safeguard. It clears when its cause ends.

## What is checked on save

A set of rules is saved only if it gives every control exactly one value whenever everything is known.

| Outcome | Cause |
| --- | --- |
| Saving is refused | Safeguards that can leave a control with no allowed value |
| | A rule that depends on itself within one moment |
| | When rules that could set each other off forever |
| | A Keep rule or command that a Safeguard always blocks |
| A question must be answered | Two rules that can disagree on one control |
| A warning is shown | A rule that can never have an effect |
| | Two commands that could arrive at the same moment by chance |

The hub keeps running the last household that passed these checks.

## Guarantees

These hold for every set of rules that passes the save checks.

- Every control has exactly one value at every moment, whatever order the rules were written in.
- No control takes a value that a Safeguard in force rules out.
- Doubt never switches anything on.
- Every command ends, either at the next word on its control or at its time limit.
- A silent part affects only the rules that read it.
- For every control, Mitty can say which rule or command decided its value.
