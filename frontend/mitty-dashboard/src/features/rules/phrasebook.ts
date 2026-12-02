// The parts a rule can mention and the words for them. The list is fixed
// until the hub serves its parts, and the ids match the hub's.

export interface ReadingPart {
  id: string;
  name: string;
  noun: string;
  unit: string;
  min: number;
  max: number;
}

export interface ControlPart {
  id: string;
  name: string;
  /** The value the part rests at. A command to any other value can be timed. */
  usual: string;
  /** Per value, its word in "keep Plant pump off" and in "stop Plant pump". */
  values: Record<string, {state: string; verb: string}>;
}

export const READINGS: ReadingPart[] = [
  {
    id: 'fern-soil',
    name: 'Fern soil',
    noun: 'moisture',
    unit: '%',
    min: 0,
    max: 100,
  },
  {id: 'tank', name: 'Tank', noun: 'level', unit: '%', min: 0, max: 100},
];

export const CONTROLS: ControlPart[] = [
  {
    id: 'plant-pump',
    name: 'Plant pump',
    usual: 'off',
    values: {
      on: {state: 'running', verb: 'run'},
      off: {state: 'off', verb: 'stop'},
    },
  },
];

export const reading = (id: string) => READINGS.find(part => part.id === id);
export const control = (id: string) => CONTROLS.find(part => part.id === id);

/** Points at another control, keeping the value when that control has it. */
export function changePart(
  current: {value: string} | undefined,
  partId: string,
): {part: string; value: string} {
  const part = control(partId);
  const values = Object.keys(part?.values ?? {});
  const value =
    current && values.includes(current.value)
      ? current.value
      : (values.find(v => v !== part?.usual) ?? '');
  return {part: partId, value};
}
