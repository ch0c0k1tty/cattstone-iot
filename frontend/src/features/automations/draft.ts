import type {Command, Condition, Duration, Rule, TimeOfDay} from './format.ts';
import {control, holdable, type Phrasebook} from './phrasebook.ts';
import {firstHole} from './sentence.ts';

/** The sentence a rule starts with: While, Every or At. */
export type Shape = 'while' | 'every' | 'at';

export interface ConditionDraft {
  reading: string;
  op: 'below' | 'above';
  number?: number;
}

export interface Target {
  part: string;
  value: string;
}

interface CommandDraft extends Target {
  /** null once "for …" is chosen and its length is still open. */
  for?: Duration | null;
}

/**
 * What has been filled in, by gap. Gaps the sentence does not show keep their
 * values.
 */
export interface Values {
  verb?: 'keep' | 'never' | 'alert';
  condition?: ConditionDraft;
  target?: Target;
  message?: string;
  every?: Duration;
  at?: TimeOfDay;
  command?: CommandDraft;
  /** null once "but only if" is added and its condition is still open. */
  onlyIf?: ConditionDraft | null;
}

export type GapName = keyof Values;

export interface Draft {
  id: string;
  shape: Shape;
  values: Values;
}

export const newDraft = (shape: Shape, id: string): Draft => ({
  id,
  shape,
  values: {},
});

export const setGap = <K extends GapName>(
  draft: Draft,
  gap: K,
  value: Values[K],
): Draft => ({...draft, values: {...draft.values, [gap]: value}});

/**
 * Points a target or command at a control and value. A command to a value the
 * part cannot hold opens its "for …" gap, since the hub runs it only for a
 * time.
 */
export function setControl(
  draft: Draft,
  gap: 'target' | 'command',
  next: Target,
  phrasebook: Phrasebook,
): Draft {
  if (gap === 'target')
    return setGap(draft, gap, {...draft.values.target, ...next});
  const command = {...draft.values.command, ...next};
  const part = control(phrasebook, next.part);
  if (part && !holdable(part, next.value)) command.for ??= null;
  return setGap(draft, gap, command);
}

const toCondition = ({reading, op, number}: ConditionDraft): Condition =>
  op === 'below' ? {reading, below: number} : {reading, above: number};

const fromCondition = (condition: Condition): ConditionDraft => ({
  reading: condition.reading,
  op: 'above' in condition ? 'above' : 'below',
  number: condition.above ?? condition.below,
});

// A length only reads, and only saves, on a value other than the usual one.
const toCommand = (
  {part, value, for: length}: CommandDraft,
  phrasebook: Phrasebook,
): Command =>
  length && value !== control(phrasebook, part)?.usual
    ? {part, value, for: length}
    : {part, value};

/** The rule a draft describes, once its sentence has no empty spot left. */
export function toRule(draft: Draft, phrasebook: Phrasebook): Rule | undefined {
  if (firstHole(draft, phrasebook)) return undefined;
  const {id, shape, values} = draft;
  // With no hole left, every gap the sentence shows is filled.
  if (shape !== 'while') {
    return {
      id,
      kind: 'when',
      trigger: shape === 'every' ? {every: values.every!} : {at: values.at!},
      ...(values.onlyIf && {onlyIf: toCondition(values.onlyIf)}),
      do: [toCommand(values.command!, phrasebook)],
    };
  }
  const during = toCondition(values.condition!);
  if (values.verb === 'alert') {
    return {id, kind: 'alert', message: values.message!, while: during};
  }
  return {id, kind: values.verb!, ...values.target!, while: during};
}

export function fromRule(rule: Rule): Draft {
  if (rule.kind === 'when') {
    return {
      id: rule.id,
      shape: 'every' in rule.trigger ? 'every' : 'at',
      values: {
        ...rule.trigger,
        command: rule.do[0],
        ...(rule.onlyIf && {onlyIf: fromCondition(rule.onlyIf)}),
      },
    };
  }
  const condition = rule.while && fromCondition(rule.while);
  return {
    id: rule.id,
    shape: 'while',
    values:
      rule.kind === 'alert'
        ? {verb: 'alert', condition, message: rule.message}
        : {
            verb: rule.kind,
            condition,
            target: {part: rule.part, value: rule.value},
          },
  };
}
