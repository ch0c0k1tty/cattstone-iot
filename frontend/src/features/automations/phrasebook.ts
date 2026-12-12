// The parts a rule can mention and the words for them. The demo build uses a
// fixed list, and a hub build replaces it with the hub's parts before the
// editor first renders.

import {durationSeconds, type Duration} from './format.ts';

export interface ReadingPart {
  id: string;
  name: string;
  noun: string;
  unit: string;
  /** The range a number must lie in. Absent for units with no fixed range. */
  min?: number;
  max?: number;
}

type Words = Record<string, {state: string; verb: string}>;

export interface ControlPart {
  id: string;
  name: string;
  /** The value the part rests at. A command to any other value can be timed. */
  usual: string;
  /** Per value, its word in "keep Plant pump off" and in "stop Plant pump". */
  values: Words;
  /**
   * The longest run the hub allows away from the usual value. Absent in the
   * demo, which has no limit.
   */
  maxRunSeconds?: number;
}

interface Parts {
  readings: ReadingPart[];
  controls: ControlPart[];
}

/** A part as GET /api/v1/parts lists it. Only the fields the editor reads. */
export interface HubPart {
  id: string;
  name: string;
  kind: 'sensor' | 'actor';
  partTypeId: string;
  readings: {property: string; unit: string}[];
  actorState: {safeState: string; maxRunSeconds: number | null} | null;
}

/**
 * The words for each type of actor. An actor whose type is missing here is left
 * out of the menus.
 */
const WORDS_BY_PART_TYPE: Record<string, Words> = {
  pump: {
    on: {state: 'running', verb: 'run'},
    off: {state: 'off', verb: 'stop'},
  },
};

const PERCENT = {min: 0, max: 100};

export const DEMO_PARTS: Parts = {
  readings: [
    {
      id: 'fern-soil',
      name: 'Fern soil',
      noun: 'moisture',
      unit: '%',
      ...PERCENT,
    },
    {id: 'tank', name: 'Tank', noun: 'level', unit: '%', ...PERCENT},
  ],
  controls: [
    {
      id: 'plant-pump',
      name: 'Plant pump',
      usual: 'off',
      values: WORDS_BY_PART_TYPE.pump,
    },
  ],
};

let parts = DEMO_PARTS;

/**
 * Replaces the parts list. A hub build calls it before the editor first
 * renders.
 */
export function setParts(next: Parts) {
  parts = next;
}

export const readings = () => parts.readings;
export const controls = () => parts.controls;
export const reading = (id: string) => readings().find(part => part.id === id);
export const control = (id: string) => controls().find(part => part.id === id);

function readingOf(part: HubPart): ReadingPart[] {
  const [first] = part.readings;
  if (!first) return [];
  const range = first.unit === '%' ? PERCENT : {};
  return [
    {
      id: part.id,
      name: part.name,
      noun: first.property,
      unit: first.unit,
      ...range,
    },
  ];
}

function controlOf(part: HubPart): ControlPart[] {
  const values = WORDS_BY_PART_TYPE[part.partTypeId];
  if (!values || !part.actorState) return [];
  const {safeState, maxRunSeconds} = part.actorState;
  return [
    {
      id: part.id,
      name: part.name,
      usual: safeState,
      values,
      ...(maxRunSeconds === null ? {} : {maxRunSeconds}),
    },
  ];
}

/** The hub's parts as the editor's readings and controls. */
export function partsFromHub(items: HubPart[]): Parts {
  return {
    readings: items.filter(p => p.kind === 'sensor').flatMap(readingOf),
    controls: items.filter(p => p.kind === 'actor').flatMap(controlOf),
  };
}

/**
 * Whether a part can stay at a value with no time limit: always in the demo,
 * only the usual value on a hub.
 */
export function holdable(part: ControlPart, value: string) {
  return part.maxRunSeconds === undefined || value === part.usual;
}

/**
 * Whether a keep or never rule may name this value. On a hub, keep holds a part
 * only at its usual value, and never cannot forbid it.
 */
export function ruleAllows(
  verb: string | undefined,
  part: ControlPart,
  value: string,
) {
  if (verb === 'keep') return holdable(part, value);
  if (verb === 'never')
    return part.maxRunSeconds === undefined || value !== part.usual;
  return true;
}

/** Whether a run of this length is within the part's limit. */
export function fitsRun(part: ControlPart, length: Duration) {
  const seconds = durationSeconds(length);
  if (part.maxRunSeconds === undefined || seconds === undefined) return true;
  return seconds <= part.maxRunSeconds;
}

/**
 * Points at another control, keeping the value when that control has it.
 * Otherwise it starts away from the usual value, among the values the rule's
 * verb allows.
 */
export function changePart(
  current: {value: string} | undefined,
  partId: string,
  verb?: string,
): {part: string; value: string} {
  const part = control(partId);
  if (!part) return {part: partId, value: ''};
  const values = Object.keys(part.values).filter(v =>
    ruleAllows(verb, part, v),
  );
  const value =
    current && values.includes(current.value)
      ? current.value
      : (values.find(v => v !== part.usual) ?? values[0] ?? '');
  return {part: partId, value};
}
