import {afterEach, describe, expect, it} from 'vitest';

import {fromRule, newDraft, setGap, toRule} from './draft.ts';
import type {Draft, Shape, Values} from './draft.ts';
import {durationSeconds, formatDuration} from './format.ts';
import type {Rule} from './format.ts';
import {
  changePart,
  control,
  DEMO_PARTS,
  fitsRun,
  holdable,
  partsFromHub,
  setParts,
  type HubPart,
} from './phrasebook.ts';
import {firstHole, openerKey, tokens, type Token} from './sentence.ts';
import {load, newId, newRuleId, SAMPLE} from './use-automations.ts';

const plain = (list: Token[]) =>
  list
    .map((t, i) => (i === 0 || t.style === 'punct' ? '' : ' ') + t.text)
    .join('');
const d = (shape: Shape, values: Values): Draft => ({id: 'r1', shape, values});
const tankLow = {reading: 'tank', op: 'below', number: 15} as const;
const soilDry = {reading: 'fern-soil', op: 'below', number: 30} as const;

describe('durations', () => {
  it('reads at most two units', () => {
    expect(formatDuration('10s')).toBe('10 secs');
    expect(formatDuration('1m')).toBe('1 min');
    expect(formatDuration('90m')).toBe('1 hr 30 mins');
    expect(formatDuration('3661s')).toBe('1 hr 1 min');
  });
  it('accepts only a whole number of s, m or h', () => {
    expect(durationSeconds('2h')).toBe(7200);
    for (const bad of ['0m', '01m', '1.5m', '10', 'm', '10d', '']) {
      expect(durationSeconds(bad)).toBeUndefined();
    }
  });
});

describe('changePart', () => {
  it('starts away from the usual value', () => {
    expect(changePart(undefined, 'plant-pump')).toStrictEqual({
      part: 'plant-pump',
      value: 'on',
    });
  });
  it('keeps a value the new part has', () => {
    expect(changePart({value: 'off'}, 'plant-pump')).toStrictEqual({
      part: 'plant-pump',
      value: 'off',
    });
  });
});

describe('sentences', () => {
  it('reads every shape as the spec words it', () => {
    const read = (shape: Shape, values: Values) =>
      plain(tokens(d(shape, values)));
    expect(read('while', {})).toBe(
      'While this is true, keep something this way.',
    );
    expect(read('every', {})).toBe('Every so often, do something.');
    expect(read('at', {})).toBe('At a certain time, do something.');
    expect(read('while', {verb: 'keep'})).toBe(
      'While this is true, keep something.',
    );
    expect(read('while', {verb: 'never'})).toBe(
      'While this is true, never let this happen.',
    );
    expect(read('while', {verb: 'alert'})).toBe(
      'While this is true, keep alert a message on.',
    );
    expect(
      read('while', {
        condition: tankLow,
        verb: 'keep',
        target: {part: 'plant-pump', value: 'off'},
      }),
    ).toBe('While Tank level is below 15%, keep Plant pump off.');
    expect(
      read('while', {
        condition: tankLow,
        verb: 'never',
        target: {part: 'plant-pump', value: 'on'},
      }),
    ).toBe('While Tank level is below 15%, never let Plant pump run.');
    expect(
      read('while', {
        condition: tankLow,
        verb: 'alert',
        message: 'Refill the plant tank',
      }),
    ).toBe(
      'While Tank level is below 15%, keep alert “Refill the plant tank” on.',
    );
    expect(
      read('every', {
        every: '30m',
        command: {part: 'plant-pump', value: 'on', for: '10s'},
        onlyIf: soilDry,
      }),
    ).toBe(
      'Every 30 mins, run Plant pump for 10 secs, but only if Fern soil moisture is below 30%.',
    );
    expect(
      read('every', {
        every: '30m',
        command: {part: 'plant-pump', value: 'on', for: null},
        onlyIf: null,
      }),
    ).toBe(
      'Every 30 mins, run Plant pump for this long, but only if this is true.',
    );
    expect(
      read('while', {condition: {reading: 'tank', op: 'above', number: 12.5}}),
    ).toBe('While Tank level is above 12.5%, keep something this way.');
    expect(read('while', {condition: {reading: 'tank', op: 'below'}})).toBe(
      'While Tank level is below a value, keep something this way.',
    );
  });

  it('hides for on the usual value', () => {
    const stop = d('at', {
      at: '07:00',
      command: {part: 'plant-pump', value: 'off', for: '10s'},
    });
    expect(plain(tokens(stop))).toBe('At 07:00, stop Plant pump.');
  });

  it('ties each token to its menu', () => {
    const list = tokens(
      d('while', {
        condition: tankLow,
        verb: 'keep',
        target: {part: 'plant-pump', value: 'off'},
      }),
    );
    expect(
      list.map(t => [t.text, t.style, t.open && openerKey(t.open)]),
    ).toStrictEqual([
      ['While', 'keyword', undefined],
      ['Tank level', 'part', 'condition:condition'],
      ['is below', 'choice', 'condition:op'],
      ['15%', 'value', 'condition:number'],
      [',', 'punct', undefined],
      ['keep', 'keyword', 'verb:verb'],
      ['Plant pump', 'part', 'target:part'],
      ['off', 'choice', 'target:value'],
      ['.', 'punct', undefined],
    ]);
  });

  it('finds the first hole in reading order', () => {
    expect(firstHole(d('while', {}))).toStrictEqual({
      gap: 'condition',
      menu: 'condition',
    });
    expect(
      firstHole(d('while', {condition: {reading: 'tank', op: 'below'}})),
    ).toStrictEqual({gap: 'condition', menu: 'number'});
    expect(
      firstHole(
        d('every', {
          every: '30m',
          command: {part: 'plant-pump', value: 'on', for: null},
        }),
      ),
    ).toStrictEqual({gap: 'command', menu: 'duration'});
    expect(
      firstHole(
        d('at', {at: '07:00', command: {part: 'plant-pump', value: 'off'}}),
      ),
    ).toBeUndefined();
  });
});

const saved: Rule[] = [
  {
    id: 'r1',
    kind: 'when',
    trigger: {every: '30m'},
    onlyIf: {reading: 'fern-soil', below: 30},
    do: [{part: 'plant-pump', value: 'on', for: '10s'}],
  },
  {
    id: 'r2',
    kind: 'never',
    part: 'plant-pump',
    value: 'on',
    while: {reading: 'tank', below: 15},
  },
  {
    id: 'r3',
    kind: 'alert',
    message: 'Refill the plant tank',
    while: {reading: 'tank', below: 15},
  },
  {
    id: 'r4',
    kind: 'keep',
    part: 'plant-pump',
    value: 'off',
    while: {reading: 'fern-soil', above: 80},
  },
  {
    id: 'r5',
    kind: 'when',
    trigger: {at: '07:00'},
    do: [{part: 'plant-pump', value: 'on'}],
  },
];

describe('conversion', () => {
  it('converts each rule to a draft and back unchanged', () => {
    for (const rule of saved)
      expect(toRule(fromRule(rule))).toStrictEqual(rule);
  });

  it('gives no rule while a hole remains', () => {
    expect(toRule(newDraft('while', 'r1'))).toBeUndefined();
    expect(toRule(setGap(fromRule(saved[4]), 'onlyIf', null))).toBeUndefined();
  });

  it('keeps filled values when the verb changes', () => {
    const keep = fromRule(saved[3]);
    const back = setGap(setGap(keep, 'verb', 'alert'), 'verb', 'keep');
    expect(toRule(back)).toStrictEqual(saved[3]);
    const alert = fromRule(saved[2]);
    expect(
      toRule(setGap(setGap(alert, 'verb', 'keep'), 'verb', 'alert')),
    ).toStrictEqual(saved[2]);
  });

  it('saves no for on the usual value, and restores it on the other', () => {
    const stop = setGap(fromRule(saved[0]), 'command', {
      part: 'plant-pump',
      value: 'off',
      for: '10s',
    });
    const stopped = toRule(stop);
    expect(stopped).toMatchObject({do: [{part: 'plant-pump', value: 'off'}]});
    expect(stopped?.kind === 'when' && stopped.do[0]).not.toHaveProperty('for');
    const run = setGap(stop, 'command', {
      part: 'plant-pump',
      value: 'on',
      for: '10s',
    });
    expect(toRule(run)).toStrictEqual(saved[0]);
  });
});

describe('storage', () => {
  it('starts from the sample when storage is unusable', () => {
    const rules = (list: unknown[]) =>
      JSON.stringify({
        version: 1,
        automations: [{id: 'a', name: 'A', rules: list}],
      });
    for (const bad of [
      null,
      '{',
      '"text"',
      '{"version":2,"automations":[]}',
      '{"version":1}',
      '{"version":1,"automations":"x"}',
      rules([{id: 'r1', kind: 'when', trigger: {every: '30m'}}]),
      rules([{id: 'r1', kind: 'sometimes'}]),
    ]) {
      expect(load(bad)).toBe(SAMPLE);
    }
  });
  it('loads a version 1 document', () => {
    const doc = {version: 1, automations: []};
    expect(load(JSON.stringify(doc))).toStrictEqual(doc);
  });
  it('holds sample rules the editor can write', () => {
    expect(SAMPLE.automations[0].rules).toStrictEqual(saved.slice(0, 3));
  });
});

describe('ids', () => {
  it('slugs automation names', () => {
    expect(newId('Water fern', [])).toBe('water-fern');
    expect(newId('Water fern', ['water-fern', 'water-fern-2'])).toBe(
      'water-fern-3',
    );
    expect(newId('!!!', [])).toBe('automation');
  });
  it('numbers rules past the highest taken', () => {
    expect(newRuleId([])).toBe('r1');
    expect(newRuleId(['r1', 'r3', 'r4'])).toBe('r5');
  });
});

const sensor = (id: string, name: string, property: string, unit = '%') =>
  ({
    id,
    name,
    kind: 'sensor',
    partTypeId: 'sensor',
    readings: [{property, unit}],
    actorState: null,
  }) satisfies HubPart;
const actor = (id: string, name: string, partTypeId: string) =>
  ({
    id,
    name,
    kind: 'actor',
    partTypeId,
    readings: [],
    actorState: {safeState: 'off', maxRunSeconds: 30},
  }) satisfies HubPart;
const HUB_PARTS: HubPart[] = [
  sensor('fern-soil', 'Fern soil', 'moisture'),
  sensor('tank', 'Tank', 'level'),
  actor('plant-pump', 'Plant pump', 'pump'),
];

describe('parts from the hub', () => {
  afterEach(() => setParts(DEMO_PARTS));

  it("turns the hub's parts into readings and controls", () => {
    const parts = partsFromHub([
      ...HUB_PARTS,
      sensor('air', 'Air', 'temperature', '°C'),
      actor('lamp', 'Lamp', 'lamp'),
    ]);
    expect(parts.readings).toStrictEqual([
      {
        id: 'fern-soil',
        name: 'Fern soil',
        noun: 'moisture',
        unit: '%',
        min: 0,
        max: 100,
      },
      {id: 'tank', name: 'Tank', noun: 'level', unit: '%', min: 0, max: 100},
      {id: 'air', name: 'Air', noun: 'temperature', unit: '°C'},
    ]);
    expect(parts.controls).toStrictEqual([
      {
        id: 'plant-pump',
        name: 'Plant pump',
        usual: 'off',
        maxRunSeconds: 30,
        values: {
          on: {state: 'running', verb: 'run'},
          off: {state: 'off', verb: 'stop'},
        },
      },
    ]);
  });

  it('limits runs on a hub', () => {
    const [pump] = partsFromHub(HUB_PARTS).controls;
    expect(holdable(pump, 'off')).toBe(true);
    expect(holdable(pump, 'on')).toBe(false);
    expect(fitsRun(pump, '30s')).toBe(true);
    expect(fitsRun(pump, '1m')).toBe(false);
    const demoPump = control('plant-pump')!;
    expect(holdable(demoPump, 'on')).toBe(true);
    expect(fitsRun(demoPump, '5m')).toBe(true);
  });

  it("reads a hub part's sentence as in the demo", () => {
    const sentences = () =>
      SAMPLE.automations[0].rules.map(rule => plain(tokens(fromRule(rule))));
    const demo = sentences();
    setParts(partsFromHub(HUB_PARTS));
    expect(sentences()).toStrictEqual(demo);
  });
});
