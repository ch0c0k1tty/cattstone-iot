import {useState, type FormEvent, type ReactNode} from 'react';

import {Button} from '@/components/ui/button.tsx';
import {Input} from '@/components/ui/input.tsx';

import {
  setControl,
  setGap,
  type ConditionDraft,
  type Draft,
  type GapName,
  type Target,
  type Values,
} from './draft.ts';
import {
  durationSeconds,
  formatDuration,
  unitOf,
  type Duration,
} from './format.ts';
import {
  changePart,
  control,
  fitsRun,
  holdable,
  ruleAllows,
  reading,
  type Phrasebook,
} from './phrasebook.ts';
import {VERB_CHOICES, wording, type Opener} from './sentence.ts';

const OPS = ['below', 'above'] as const;
const EVERY_PRESETS = ['5m', '15m', '30m', '1h', '6h'];
const FOR_PRESETS = ['10s', '30s', '1m', '5m'];

/** What can go in a gap: a list to pick from, or a field to type in. */
export function GapMenu({
  draft,
  open: {gap, menu},
  phrasebook,
  onChange,
}: {
  draft: Draft;
  open: Opener;
  phrasebook: Phrasebook;
  onChange: (draft: Draft) => void;
}) {
  const {values} = draft;
  const set = <K extends GapName>(name: K, value: Values[K]) =>
    onChange(setGap(draft, name, value));

  // Two gaps hold a condition, and two hold a control with its value.
  const conditionGap = gap === 'onlyIf' ? 'onlyIf' : 'condition';
  const condition = values[conditionGap];
  const setCondition = (next: ConditionDraft) => set(conditionGap, next);
  const controlGap = gap === 'command' ? 'command' : 'target';
  const chosen = values[controlGap];
  const setChosen = (next: Target) =>
    onChange(setControl(draft, controlGap, next, phrasebook));
  // A keep or never rule limits the values its part can take.
  const verb = gap === 'target' ? values.verb : undefined;

  switch (menu) {
    case 'verb':
      return choices(
        VERB_CHOICES.map(({verb, label}) => ({
          label,
          current: values.verb === verb,
          pick: () => set('verb', verb),
        })),
      );
    case 'condition':
      return choices(
        phrasebook.readings.flatMap(part =>
          OPS.map(op => ({
            label: `${part.name} ${part.noun} is ${op} …`,
            current: condition?.reading === part.id && condition.op === op,
            pick: () => setCondition({reading: part.id, op}),
          })),
        ),
      );
    case 'op':
      return (
        condition &&
        choices(
          OPS.map(op => ({
            label: `is ${op}`,
            current: condition.op === op,
            pick: () => setCondition({...condition, op}),
          })),
        )
      );
    case 'number': {
      const part = condition && reading(phrasebook, condition.reading);
      if (!condition || !part) return null;
      return (
        <Entry
          type="number"
          initial={condition.number === undefined ? '' : `${condition.number}`}
          suffix={<span className="text-muted-foreground">{part.unit}</span>}
          check={text => {
            const number = Number(text);
            if (text === '' || Number.isNaN(number)) return 'Enter a number.';
            const {min, max} = part;
            if (min !== undefined && max !== undefined) {
              if (number < min || number > max) {
                return `Enter a number from ${min} to ${max}.`;
              }
            }
            return undefined;
          }}
          onDone={text => setCondition({...condition, number: Number(text)})}
        />
      );
    }
    case 'part':
      return choices(
        phrasebook.controls.map(part => ({
          label: part.name,
          current: chosen?.part === part.id,
          pick: () => setChosen(changePart(phrasebook, chosen, part.id, verb)),
        })),
      );
    case 'value': {
      const part = chosen && control(phrasebook, chosen.part);
      if (!part) return null;
      return choices(
        Object.entries(part.values)
          .filter(([value]) => ruleAllows(verb, part, value))
          .map(([value, words]) => ({
            label: words[wording(gap, values)],
            current: chosen.value === value,
            pick: () => setChosen({part: part.id, value}),
          })),
      );
    }
    case 'command':
      return choices(
        phrasebook.controls.flatMap(part =>
          Object.entries(part.values).flatMap(([value, words]) => {
            const label = `${words.verb} ${part.name}`;
            const command = {part: part.id, value};
            const untimed = {label, pick: () => set('command', command)};
            const timed = {
              label: `${label} for …`,
              pick: () => set('command', {...command, for: null}),
            };
            if (value === part.usual) return [untimed];
            return holdable(part, value) ? [untimed, timed] : [timed];
          }),
        ),
      );
    case 'duration': {
      if (gap === 'every') {
        return (
          <DurationEntry
            presets={EVERY_PRESETS}
            current={values.every}
            onPick={length => set('every', length)}
          />
        );
      }
      const {command} = values;
      const part = command && control(phrasebook, command.part);
      return (
        command &&
        part && (
          <DurationEntry
            presets={FOR_PRESETS.filter(preset => fitsRun(part, preset))}
            maxSeconds={part.maxRunSeconds}
            current={command.for ?? undefined}
            onPick={length => set('command', {...command, for: length})}
          />
        )
      );
    }
    case 'time':
      return (
        <Entry
          type="time"
          initial={values.at ?? ''}
          check={text =>
            /^\d\d:\d\d$/.test(text) ? undefined : 'Enter a time.'
          }
          onDone={text => set('at', text)}
        />
      );
    case 'message':
      return (
        <Entry
          type="text"
          initial={values.message ?? ''}
          placeholder="What the alert says"
          check={text => (text.trim() ? undefined : 'Enter a message.')}
          onDone={text => set('message', text.trim())}
        />
      );
  }
}

function choices(list: {label: string; current?: boolean; pick: () => void}[]) {
  return (
    <div className="flex flex-col">
      {list.map(choice => (
        <Button
          key={choice.label}
          variant={choice.current ? 'secondary' : 'ghost'}
          className="justify-start"
          onClick={choice.pick}
        >
          {choice.label}
        </Button>
      ))}
    </div>
  );
}

/** A field with a Done button that only accepts what check allows. */
function Entry({
  type,
  initial,
  placeholder,
  suffix,
  check,
  onDone,
}: {
  type: 'number' | 'time' | 'text';
  initial: string;
  placeholder?: string;
  suffix?: ReactNode;
  check: (text: string) => string | undefined;
  onDone: (text: string) => void;
}) {
  const [text, setText] = useState(initial);
  const [error, setError] = useState<string>();

  const submit = (event: FormEvent) => {
    event.preventDefault();
    const problem = check(text);
    if (problem) setError(problem);
    else onDone(text);
  };

  return (
    <form className="flex flex-col gap-2" onSubmit={submit}>
      <div className="flex items-center gap-2">
        <Input
          autoFocus
          type={type}
          value={text}
          placeholder={placeholder}
          aria-invalid={error !== undefined}
          onChange={event => setText(event.target.value)}
        />
        {suffix}
        <Button type="submit" size="sm">
          Done
        </Button>
      </div>
      {error && <p className="text-destructive">{error}</p>}
    </form>
  );
}

function DurationEntry({
  presets,
  maxSeconds,
  current,
  onPick,
}: {
  presets: Duration[];
  /** The longest duration allowed. Without it any length goes. */
  maxSeconds?: number;
  current: Duration | undefined;
  onPick: (length: Duration) => void;
}) {
  const [unit, setUnit] = useState(unitOf(current ?? presets[0]));
  return (
    <div className="flex flex-col gap-2">
      <div className="grid grid-cols-3 gap-1">
        {presets.map(preset => (
          <Button
            key={preset}
            size="sm"
            variant={preset === current ? 'secondary' : 'outline'}
            onClick={() => onPick(preset)}
          >
            {formatDuration(preset)}
          </Button>
        ))}
      </div>
      <Entry
        type="number"
        initial={current ? current.slice(0, -1) : ''}
        suffix={
          <select
            aria-label="Unit"
            className="h-7 rounded-md border bg-background px-1"
            value={unit}
            onChange={event => setUnit(event.target.value)}
          >
            <option value="s">secs</option>
            <option value="m">mins</option>
            <option value="h">hrs</option>
          </select>
        }
        check={text => {
          const seconds = durationSeconds(`${text}${unit}`);
          if (seconds === undefined) return 'Enter a whole number above 0.';
          if (maxSeconds !== undefined && seconds > maxSeconds) {
            const max = formatDuration(`${maxSeconds}s`);
            return `Enter a duration up to ${max}.`;
          }
          return undefined;
        }}
        onDone={text => onPick(`${text}${unit}`)}
      />
    </div>
  );
}
