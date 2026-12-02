# Mitty Rule Format (Draft)

Automations are stored as JSON. The dashboard builds them, and the hub checks and runs them.

## Requirements

* Readable by eye, with spelled-out keys
* Parts named by their hub part IDs
* Complete rules only. A rule still being built stays in the dashboard until it has every field.

## Document

```json
{
  "version": 1,
  "automations": []
}
```

| Field | Meaning |
|-------|---------|
| `version` | Format version. Starts at `1`. A reader rejects any version it does not support. |
| `automations` | The household's automations, in the order the dashboard lists them. |

## Automation

```json
{"id": "water-fern", "name": "Water fern", "rules": []}
```

| Field | Meaning |
|-------|---------|
| `id` | Lowercase letters, digits and hyphens. Unique within the household. Does not change when the automation is renamed. |
| `name` | The name shown in the dashboard. |
| `rules` | The automation's rules, in the order the dashboard shows them. |

## Rules

Every rule has an `id` and a `kind`. The `id` is unique within its automation and stays the same while the rule is edited, so the hub can refer to a rule, such as the one that blocked a command, without sending its text.

| `kind` | What it does | Fields |
|--------|--------------|--------|
| `keep` | Holds a part at a value, optionally only while a condition holds | `part`, `value`, `while` (optional) |
| `never` | Stops a part from taking a value, optionally only while a condition holds | `part`, `value`, `while` (optional) |
| `when` | Gives commands each time a trigger fires | `trigger`, `onlyIf` (optional), `do` |
| `alert` | Shows a message while a condition holds | `message`, `while` |

The dashboard shows each rule as a sentence. The words come from the part's type, such as "run" and "stop" for a pump, so the format stores values and never wording.

### `keep`

```json
{
  "id": "r1",
  "kind": "keep",
  "part": "plant-pump",
  "value": "off",
  "while": {"reading": "fern-soil", "above": 60}
}
```

> While Fern soil moisture is above 60%, keep Plant pump off.

Without `while`, the rule always applies.

> Keep Plant pump off.

### `never`

```json
{
  "id": "r2",
  "kind": "never",
  "part": "plant-pump",
  "value": "on",
  "while": {"reading": "tank", "below": 15}
}
```

> While Tank level is below 15%, never let Plant pump run.

### `when`

```json
{
  "id": "r3",
  "kind": "when",
  "trigger": {"every": "30m"},
  "onlyIf": {"reading": "fern-soil", "below": 30},
  "do": [{"part": "plant-pump", "value": "on", "for": "10s"}]
}
```

> Every 30 mins, run Plant pump for 10 secs, but only if Fern soil moisture is below 30%.

| Field | Meaning |
|-------|---------|
| `trigger` | `{"every": duration}` fires repeatedly at that interval. `{"at": time}` fires once a day at that time. |
| `onlyIf` | A condition checked when the trigger fires. The commands are given only if it holds. |
| `do` | One or more [commands](#commands), given in order. |

### `alert`

```json
{
  "id": "r4",
  "kind": "alert",
  "message": "Refill the plant tank",
  "while": {"reading": "tank", "below": 15}
}
```

> While Tank level is below 15%, keep alert "Refill the plant tank" on.

## Conditions

A condition compares one reading with a number.

```json
{"reading": "fern-soil", "below": 30}
```

| Field | Meaning |
|-------|---------|
| `reading` | The part ID of a sensor. The reading is the part's one property, such as moisture for a soil sensor. |
| `below` or `above` | The number to compare with, in the reading's unit and within its range. Exactly one of the two. |

## Commands

```json
{"part": "plant-pump", "value": "on", "for": "10s"}
```

| Field | Meaning |
|-------|---------|
| `part` | The part ID of a control. |
| `value` | A value the part accepts, such as `on` or `off` for a pump. |
| `for` | Optional. A duration after which the part goes back to what it was doing. |

## Durations and times

A duration is a whole number followed by `s`, `m` or `h`, such as `"10s"`, `"30m"` or `"2h"`. A time of day is `"HH:MM"` on a 24-hour clock in the hub's local time, such as `"07:00"`.

## Validity

A reader rejects the whole document if any of the following is true.
* A part ID is not a part of the household, or is the wrong kind of part for its field.
* A value is not one the part accepts, or a number is outside the reading's range.
* Two automations share an `id`, or two rules in one automation share an `id`.
* A duration or time does not match [the forms above](#durations-and-times).
* A required field is missing, or an object has a field this format does not define.

## Example

The demo household's watering automation.

```json
{
  "version": 1,
  "automations": [
    {
      "id": "water-fern",
      "name": "Water fern",
      "rules": [
        {
          "id": "r1",
          "kind": "when",
          "trigger": {"every": "30m"},
          "onlyIf": {"reading": "fern-soil", "below": 30},
          "do": [{"part": "plant-pump", "value": "on", "for": "10s"}]
        },
        {
          "id": "r2",
          "kind": "never",
          "part": "plant-pump",
          "value": "on",
          "while": {"reading": "tank", "below": 15}
        },
        {
          "id": "r3",
          "kind": "alert",
          "message": "Refill the plant tank",
          "while": {"reading": "tank", "below": 15}
        }
      ]
    }
  ]
}
```

## Not covered yet

* Conditions that combine others with `all`, `any` or `not`
* Triggers from a button press
* Which rule wins when two rules ask for different values of the same part
