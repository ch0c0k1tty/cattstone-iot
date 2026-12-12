// The rule format from shared/rule_format.md. Keep the two in step.

/** A whole number followed by s, m or h, such as "10s" or "30m". */
export type Duration = string;

/** "HH:MM" on a 24-hour clock, such as "07:00". */
export type TimeOfDay = string;

/**
 * Compares one reading with a number. Exactly one of below and above is set.
 */
export interface Condition {
  reading: string;
  below?: number;
  above?: number;
}

export type Trigger = {every: Duration} | {at: TimeOfDay};

export interface Command {
  part: string;
  value: string;
  for?: Duration;
}

export type Rule =
  | {
      id: string;
      kind: 'keep' | 'never';
      part: string;
      value: string;
      while?: Condition;
    }
  | {
      id: string;
      kind: 'when';
      trigger: Trigger;
      onlyIf?: Condition;
      do: Command[];
    }
  | {id: string; kind: 'alert'; message: string; while: Condition};

export interface Automation {
  id: string;
  name: string;
  rules: Rule[];
}

export interface RuleDocument {
  version: 1;
  automations: Automation[];
}

const SECONDS = {s: 1, m: 60, h: 3600} as const;

/** The duration in seconds, or undefined if it is not a valid duration. */
export function durationSeconds(duration: Duration): number | undefined {
  const match = /^([1-9]\d*)([smh])$/.exec(duration);
  if (!match) return undefined;
  return Number(match[1]) * SECONDS[match[2] as keyof typeof SECONDS];
}

/** A duration's unit letter, or seconds when there is no duration. */
export const unitOf = (duration: Duration | undefined): string =>
  duration?.slice(-1) ?? 's';

const plural = new Intl.PluralRules('en-US');

/** "10 secs", "30 mins", "1 hr 30 mins": at most two units. */
export function formatDuration(duration: Duration): string {
  let rest = durationSeconds(duration) ?? 0;
  const words: string[] = [];
  for (const [unit, size] of [
    ['hr', 3600],
    ['min', 60],
    ['sec', 1],
  ] as const) {
    const count = Math.floor(rest / size);
    if (count > 0 && words.length < 2) {
      words.push(
        `${count} ${unit}${plural.select(count) === 'one' ? '' : 's'}`,
      );
      rest -= count * size;
    }
  }
  return words.join(' ');
}
