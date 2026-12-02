import type {Duration, TimeOfDay} from './format.ts';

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

export interface CommandDraft extends Target {
  /** null once "for …" is chosen and its length is still open. */
  for?: Duration | null;
}

/** What has been filled in, by gap. Gaps the sentence does not show keep their values. */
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

/** A rule being written. */
export interface Draft {
  id: string;
  shape: Shape;
  values: Values;
}
