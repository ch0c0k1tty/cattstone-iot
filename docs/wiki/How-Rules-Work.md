# How Rules Work

On this page a complete rule appears as an indented quote, and words taken from a rule appear in `code font`. Italics inside a rule mark names the household chose.

## Controls

A **control** is anything whose value Mitty decides. It is either a part's output, such as a pump, or a **Setting**, which is a value a person sets, such as Vacation mode.

Every control has a **usual value**, where it sits when nothing acts on it. A pump's usual value is off.

## Kinds of rules

A rule's first words say when it applies, and its verb says how firmly.

### `Keep`

> While *Air is dirty*, keep *Fan* on.

A `Keep` rule asks for a value while its condition holds. A person's command overrides it.

### Safeguard

> While *Tank* level is low, never let *Plant pump* run.

A Safeguard rules values out while its condition holds. It binds every command, a person's included, and is written with `never let` or `must`.

### `When`

> Every 30 mins, run *Plant pump* for 10 secs, but only if *Soil is dry*.

A `When` rule acts at a moment, by giving a command or by running something for a set time. It opens with `When`, `Every`, or `At`.

### Alert

> While *Tank* level is low, keep alert "Refill the tank" on.

An Alert rule shows the household a message while its condition holds.

### Related terms

- *Air is dirty* and *Soil is dry* above are **Situations**. A Situation is a named condition that any rule can reuse.
- A **Limit** is a restriction built into a part's hardware. It acts as a Safeguard that nobody can remove.
- An **automation** is a named group of rules.

## How a control's value is chosen

Five sources can set a control. Each one that has something to say replaces the answer of those before it.

1. The usual value
2. The `Keep` rule that currently wins on this control
3. A rule's command
4. A person's command
5. Safeguards in force

Safeguards move the result only as far as needed to make it allowed. In the same way, a control leaves its usual value only as far as its rules require.

## Rules that disagree

Each control keeps an ordered **list** of the rules that set it. If two of them hold at once and ask for different values, the higher one wins.

- A narrower rule goes above a wider one automatically. A lamp rule for an occupied room during a movie outranks one for any occupied room.
- Otherwise Mitty asks once, as the second rule is saved, which should win. The answer is stored in the list.
- The order of cards on screen and the age of a rule decide nothing.

## Commands

A command asks a control to take a value from now on. A person gives one with a tap in the dashboard or a button on a bud, and a `When` rule can give one too.

A command either takes effect or is refused with its reason.

- **Refused by a Safeguard.** Mitty names the Safeguard. Nothing is stored, so nothing happens later when the Safeguard lifts.
- **Refused by silence.** A part that has stopped reporting takes no commands.
- **Taken.** The command stands until another arrives or the rules change their answer. A lamp tapped off while a `Keep` rule holds it on stays off until that rule next changes.

A person's command also has a time limit, so a forgotten tap cannot override the rules forever.

## Unknown readings

A reading that stops arriving is **silent**, and its value is **unknown**. Conditions use three-valued logic, and the two firmness levels treat unknown differently.

| Rule | Applies when its condition is |
| --- | --- |
| `Keep` | True |
| Safeguard | True or unknown |

A rule can test for silence, as in `but only if Soil is unknown`. For every silent part that a rule depends on, Mitty raises a [notice](#alerts-and-notices) that names the part and what runs without it.

A person can **bypass** a Safeguard for a set time, for example while a tank float is stuck at low. The bypass is shown while it lasts and ends on its own. It cannot touch a Limit.

## Time and memory

Most rules have no memory. They hold exactly while their condition does, so they are correct again immediately after a restart.

A few constructs remember, among them `for at least`, `in the last`, `At 07:00`, and `Every 30 mins`. They update their memory only on known values.

- `When` on a condition fires once per real change, as the condition starts to hold. A dip through unknown and back does not fire it, and a restart does not either.
- `At 07:00` fires at most once per day, whatever happens to the clock.
- An event Mitty learns about late, such as a button press reported after an outage, is placed at the moment it happened.

## Alerts and notices

An Alert rule holds its alert while a condition lasts. A `When` rule can also raise one with `alert me`, and that alert stays until someone dismisses it.

| State | Meaning |
| --- | --- |
| Clear | Nothing to show |
| Raised | Its cause began. Only this state sends a notification. |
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
| | `When` rules that could set each other off forever |
| | A `Keep` rule or command that a Safeguard always blocks |
| A question must be answered | Two rules that can disagree on one control |
| A warning is shown | A rule that can never have an effect |
| | Two commands that could arrive at the same moment by chance |

The hub keeps running the last household that passed.

## Guarantees

These hold for every saved set of rules.

- Every control has exactly one value at every moment, whatever order the rules were written in.
- No control takes a value that a Safeguard in force rules out.
- An unknown value never switches anything on.
- Every command ends, either when something later decides its control or at its time limit.
- A silent part affects only the rules that read it.
- For every control, Mitty can say which rule or command decided its value.
