import type {ReactNode} from 'react';

import {Choices} from './Choices.tsx';
import {
  setControl,
  setGap,
  type CommandDraft,
  type Draft,
  type GapName,
} from './draft.ts';
import {DurationEntry} from './DurationEntry.tsx';
import {Entry} from './Entry.tsx';
import {
  changePart,
  control,
  fitsRun,
  holdable,
  reading,
  ruleAllows,
  type Phrasebook,
} from './phrasebook.ts';
import {VERB_CHOICES, wording, type Opener} from './sentence.ts';

const OPS = ['below', 'above'] as const;
const EVERY_PRESETS = ['5m', '15m', '30m', '1h', '6h'];
const FOR_PRESETS = ['10s', '30s', '1m', '5m'];

/** What every menu gets: the rule, the gap it fills, and the parts. */
interface MenuProps {
  draft: Draft;
  gap: GapName;
  phrasebook: Phrasebook;
  onChange: (draft: Draft) => void;
}

/** What can go in a gap: a list to pick from, or a field to type in. */
export function GapMenu({
  open: {gap, menu},
  ...props
}: Omit<MenuProps, 'gap'> & {open: Opener}) {
  const Menu = MENUS[menu];
  return <Menu gap={gap} {...props} />;
}

// Two gaps hold a condition, and two hold a control with its value.
const conditionGap = (gap: GapName) =>
  gap === 'onlyIf' ? 'onlyIf' : 'condition';
const controlGap = (gap: GapName) => (gap === 'command' ? 'command' : 'target');

/** The verb of a keep or never rule, which limits the values a part takes. */
const limitingVerb = (draft: Draft, gap: GapName) =>
  gap === 'target' ? draft.values.verb : undefined;

function VerbMenu({draft, onChange}: MenuProps) {
  return (
    <Choices
      list={VERB_CHOICES.map(({verb, label}) => ({
        label,
        current: draft.values.verb === verb,
        pick: () => onChange(setGap(draft, 'verb', verb)),
      }))}
    />
  );
}

function ConditionMenu({draft, gap, phrasebook, onChange}: MenuProps) {
  const name = conditionGap(gap);
  const condition = draft.values[name];
  return (
    <Choices
      list={phrasebook.readings.flatMap(part =>
        OPS.map(op => ({
          label: `${part.name} ${part.noun} is ${op} …`,
          current: condition?.reading === part.id && condition.op === op,
          pick: () => onChange(setGap(draft, name, {reading: part.id, op})),
        })),
      )}
    />
  );
}

function OpMenu({draft, gap, onChange}: MenuProps) {
  const name = conditionGap(gap);
  const condition = draft.values[name];
  if (!condition) return null;
  return (
    <Choices
      list={OPS.map(op => ({
        label: `is ${op}`,
        current: condition.op === op,
        pick: () => onChange(setGap(draft, name, {...condition, op})),
      }))}
    />
  );
}

function NumberMenu({draft, gap, phrasebook, onChange}: MenuProps) {
  const name = conditionGap(gap);
  const condition = draft.values[name];
  const part = condition && reading(phrasebook, condition.reading);
  if (!condition || !part) return null;
  const check = (text: string) => {
    const number = Number(text);
    if (text === '' || Number.isNaN(number)) return 'Enter a number.';
    const {min, max} = part;
    const ranged = min !== undefined && max !== undefined;
    if (ranged && (number < min || number > max)) {
      return `Enter a number from ${min} to ${max}.`;
    }
    return undefined;
  };
  return (
    <Entry
      type="number"
      initial={condition.number === undefined ? '' : `${condition.number}`}
      suffix={<span className="text-muted-foreground">{part.unit}</span>}
      check={check}
      onDone={text =>
        onChange(setGap(draft, name, {...condition, number: Number(text)}))
      }
    />
  );
}

function PartMenu({draft, gap, phrasebook, onChange}: MenuProps) {
  const name = controlGap(gap);
  const chosen = draft.values[name];
  const verb = limitingVerb(draft, gap);
  return (
    <Choices
      list={phrasebook.controls.map(part => ({
        label: part.name,
        current: chosen?.part === part.id,
        pick: () => {
          const next = changePart(phrasebook, chosen, part.id, verb);
          onChange(setControl(draft, name, next, phrasebook));
        },
      }))}
    />
  );
}

function ValueMenu({draft, gap, phrasebook, onChange}: MenuProps) {
  const name = controlGap(gap);
  const chosen = draft.values[name];
  const part = chosen && control(phrasebook, chosen.part);
  if (!part) return null;
  const verb = limitingVerb(draft, gap);
  return (
    <Choices
      list={Object.entries(part.values)
        .filter(([value]) => ruleAllows(verb, part, value))
        .map(([value, words]) => ({
          label: words[wording(gap, draft.values)],
          current: chosen.value === value,
          pick: () =>
            onChange(
              setControl(draft, name, {part: part.id, value}, phrasebook),
            ),
        }))}
    />
  );
}

function CommandMenu({draft, phrasebook, onChange}: MenuProps) {
  const set = (command: CommandDraft) =>
    onChange(setGap(draft, 'command', command));
  return (
    <Choices
      list={phrasebook.controls.flatMap(part =>
        Object.entries(part.values).flatMap(([value, words]) => {
          const label = `${words.verb} ${part.name}`;
          const command = {part: part.id, value};
          const untimed = {label, pick: () => set(command)};
          const timed = {
            label: `${label} for …`,
            pick: () => set({...command, for: null}),
          };
          if (value === part.usual) return [untimed];
          return holdable(part, value) ? [untimed, timed] : [timed];
        }),
      )}
    />
  );
}

function DurationMenu({draft, gap, phrasebook, onChange}: MenuProps) {
  const {every, command} = draft.values;
  if (gap === 'every') {
    return (
      <DurationEntry
        presets={EVERY_PRESETS}
        current={every}
        onPick={length => onChange(setGap(draft, 'every', length))}
      />
    );
  }
  const part = command && control(phrasebook, command.part);
  if (!command || !part) return null;
  return (
    <DurationEntry
      presets={FOR_PRESETS.filter(preset => fitsRun(part, preset))}
      maxSeconds={part.maxRunSeconds}
      current={command.for ?? undefined}
      onPick={length =>
        onChange(setGap(draft, 'command', {...command, for: length}))
      }
    />
  );
}

function TimeMenu({draft, onChange}: MenuProps) {
  return (
    <Entry
      type="time"
      initial={draft.values.at ?? ''}
      check={text => (/^\d\d:\d\d$/.test(text) ? undefined : 'Enter a time.')}
      onDone={text => onChange(setGap(draft, 'at', text))}
    />
  );
}

function MessageMenu({draft, onChange}: MenuProps) {
  return (
    <Entry
      type="text"
      initial={draft.values.message ?? ''}
      placeholder="What the alert says"
      check={text => (text.trim() ? undefined : 'Enter a message.')}
      onDone={text => onChange(setGap(draft, 'message', text.trim()))}
    />
  );
}

const MENUS: Record<Opener['menu'], (props: MenuProps) => ReactNode> = {
  verb: VerbMenu,
  condition: ConditionMenu,
  op: OpMenu,
  number: NumberMenu,
  part: PartMenu,
  value: ValueMenu,
  command: CommandMenu,
  duration: DurationMenu,
  time: TimeMenu,
  message: MessageMenu,
};
