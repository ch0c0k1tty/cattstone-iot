import {afterEach, describe, expect, it, vi} from 'vitest';

import {fromRule, newDraft, setControl, setGap, toRule} from './draft.ts';
import type {Draft, Shape, Values} from './draft.ts';
import {durationSeconds, formatDuration, unitOf} from './format.ts';
import type {Rule} from './format.ts';
import {
  changePart,
  control,
  DEMO_PHRASEBOOK as DEMO,
  fitsRun,
  holdable,
  phrasebookFromHub,
  ruleAllows,
  type HubPart,
  type Phrasebook,
} from './phrasebook.ts';
import {firstHole, openerKey, tokens, type Token} from './sentence.ts';
import {HubError} from '@/features/hub/request.ts';
import {HubAuthError, setHubToken} from '@/features/hub/token.ts';
import {stubBrowser, stubFetch} from '@/test/hub-stubs.ts';

import {hubRules, problemFrom} from './hub-rules.ts';
import {load, localRules, SAMPLE} from './storage.ts';
import {newId, newRuleId, oneAtATime} from './use-automations.ts';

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

describe('unitOf', () => {
  it("reads a duration's unit, or seconds without one", () => {
    expect(unitOf('5m')).toBe('m');
    expect(unitOf(undefined)).toBe('s');
  });
});

describe('oneAtATime', () => {
  it('refuses a second write to the same key until the first settles', async () => {
    let finish = () => {};
    const writes = oneAtATime(() => {});
    const first = writes.run(
      'a',
      () => new Promise<boolean>(resolve => (finish = () => resolve(true))),
    );
    expect(writes.busy('a')).toBe(true);
    const second = vi.fn(() => Promise.resolve(true));
    expect(await writes.run('a', second)).toBe(false);
    expect(second).not.toHaveBeenCalled();
    expect(await writes.run('b', () => Promise.resolve(true))).toBe(true);
    finish();
    expect(await first).toBe(true);
    expect(writes.busy('a')).toBe(false);
    expect(await writes.run('a', second)).toBe(true);
  });
});

describe('changePart', () => {
  it('starts away from the usual value', () => {
    expect(changePart(DEMO, undefined, 'plant-pump')).toStrictEqual({
      part: 'plant-pump',
      value: 'on',
    });
  });
  it('keeps a value the new part has', () => {
    expect(changePart(DEMO, {value: 'off'}, 'plant-pump')).toStrictEqual({
      part: 'plant-pump',
      value: 'off',
    });
  });
});

describe('sentences', () => {
  it('reads every shape as the spec words it', () => {
    const read = (shape: Shape, values: Values) =>
      plain(tokens(d(shape, values), DEMO));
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
    expect(plain(tokens(stop, DEMO))).toBe('At 07:00, stop Plant pump.');
  });

  it('ties each token to its menu', () => {
    const list = tokens(
      d('while', {
        condition: tankLow,
        verb: 'keep',
        target: {part: 'plant-pump', value: 'off'},
      }),
      DEMO,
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
    expect(firstHole(d('while', {}), DEMO)).toStrictEqual({
      gap: 'condition',
      menu: 'condition',
    });
    expect(
      firstHole(d('while', {condition: {reading: 'tank', op: 'below'}}), DEMO),
    ).toStrictEqual({gap: 'condition', menu: 'number'});
    expect(
      firstHole(
        d('every', {
          every: '30m',
          command: {part: 'plant-pump', value: 'on', for: null},
        }),
        DEMO,
      ),
    ).toStrictEqual({gap: 'command', menu: 'duration'});
    expect(
      firstHole(
        d('at', {at: '07:00', command: {part: 'plant-pump', value: 'off'}}),
        DEMO,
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
      expect(toRule(fromRule(rule), DEMO)).toStrictEqual(rule);
  });

  it('gives no rule while a hole remains', () => {
    expect(toRule(newDraft('while', 'r1'), DEMO)).toBeUndefined();
    expect(
      toRule(setGap(fromRule(saved[4]), 'onlyIf', null), DEMO),
    ).toBeUndefined();
  });

  it('keeps filled values when the verb changes', () => {
    const keep = fromRule(saved[3]);
    const back = setGap(setGap(keep, 'verb', 'alert'), 'verb', 'keep');
    expect(toRule(back, DEMO)).toStrictEqual(saved[3]);
    const alert = fromRule(saved[2]);
    expect(
      toRule(setGap(setGap(alert, 'verb', 'keep'), 'verb', 'alert'), DEMO),
    ).toStrictEqual(saved[2]);
  });

  it('saves no for on the usual value, and restores it on the other', () => {
    const stop = setGap(fromRule(saved[0]), 'command', {
      part: 'plant-pump',
      value: 'off',
      for: '10s',
    });
    const stopped = toRule(stop, DEMO);
    expect(stopped).toMatchObject({do: [{part: 'plant-pump', value: 'off'}]});
    expect(stopped?.kind === 'when' && stopped.do[0]).not.toHaveProperty('for');
    const run = setGap(stop, 'command', {
      part: 'plant-pump',
      value: 'on',
      for: '10s',
    });
    expect(toRule(run, DEMO)).toStrictEqual(saved[0]);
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
const HUB = phrasebookFromHub(HUB_PARTS);

describe('parts from the hub', () => {
  it("turns the hub's parts into readings and controls", () => {
    const parts = phrasebookFromHub([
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
    const [pump] = HUB.controls;
    expect(holdable(pump, 'off')).toBe(true);
    expect(holdable(pump, 'on')).toBe(false);
    expect(fitsRun(pump, '30s')).toBe(true);
    expect(fitsRun(pump, '1m')).toBe(false);
    const demoPump = control(DEMO, 'plant-pump')!;
    expect(holdable(demoPump, 'on')).toBe(true);
    expect(fitsRun(demoPump, '5m')).toBe(true);
  });

  it('picks a value the part can hold for a keep rule', () => {
    const off = {part: 'plant-pump', value: 'off'};
    expect(changePart(HUB, undefined, 'plant-pump', 'keep')).toStrictEqual(off);
    expect(changePart(HUB, {value: 'on'}, 'plant-pump', 'keep')).toStrictEqual(
      off,
    );
    expect(changePart(HUB, undefined, 'plant-pump')).toStrictEqual({
      part: 'plant-pump',
      value: 'on',
    });
  });

  it('never forbids a part its usual value on a hub', () => {
    const demoPump = control(DEMO, 'plant-pump')!;
    expect(ruleAllows('never', demoPump, 'off')).toBe(true);
    const pump = control(HUB, 'plant-pump')!;
    expect(ruleAllows('never', pump, 'off')).toBe(false);
    expect(ruleAllows('never', pump, 'on')).toBe(true);
    expect(ruleAllows('keep', pump, 'on')).toBe(false);
    expect(ruleAllows(undefined, pump, 'on')).toBe(true);
    const on = {part: 'plant-pump', value: 'on'};
    expect(
      changePart(HUB, {value: 'off'}, 'plant-pump', 'never'),
    ).toStrictEqual(on);
  });

  it('opens a time for a command the part cannot hold', () => {
    const draft = newDraft('every', 'r1');
    const run = {part: 'plant-pump', value: 'on'};
    const stop = {part: 'plant-pump', value: 'off'};
    const command = (d: Draft) => d.values.command;
    expect(command(setControl(draft, 'command', run, HUB))).toStrictEqual({
      ...run,
      for: null,
    });
    const timed = setGap(draft, 'command', {...stop, for: '30s'});
    expect(command(setControl(timed, 'command', run, HUB))).toStrictEqual({
      ...run,
      for: '30s',
    });
    expect(command(setControl(draft, 'command', stop, HUB))).toStrictEqual(
      stop,
    );
    expect(setControl(draft, 'target', run, HUB).values.target).toStrictEqual(
      run,
    );
  });

  it("reads a hub part's sentence as in the demo", () => {
    const sentences = (phrasebook: Phrasebook) =>
      SAMPLE.automations[0].rules.map(rule =>
        plain(tokens(fromRule(rule), phrasebook)),
      );
    expect(sentences(HUB)).toStrictEqual(sentences(DEMO));
  });
});

describe('problemFrom', () => {
  it("reads the hub's rejection", () => {
    const message = 'Tank has no value "open".';
    const body = {code: 'invalid_automation', message, ruleId: 'r2'};
    expect(problemFrom(new HubError(422, body, message))).toStrictEqual({
      ruleId: 'r2',
      message,
    });
    const outside = {...body, ruleId: null};
    expect(problemFrom(new HubError(422, outside, message))).toStrictEqual({
      ruleId: null,
      message,
    });
    expect(problemFrom(new Error('Failed to fetch'))).toStrictEqual({
      ruleId: null,
      message: 'Failed to fetch',
    });
    expect(problemFrom(new HubAuthError())).toBeNull();
  });
});

describe('hubRules', () => {
  afterEach(() => vi.unstubAllGlobals());

  it('creates with If-None-Match and reports a taken id', async () => {
    stubBrowser();
    setHubToken('token-for-tests');
    const calls = stubFetch(() => ({
      status: 412,
      body: {code: 'automation_exists'},
    }));
    const automation = {id: 'water-fern', name: 'Water fern', rules: []};
    const error: unknown = await hubRules
      .create(automation)
      .catch((e: unknown) => e);
    expect(calls[0].url).toBe('/api/v1/automations/water-fern');
    expect(calls[0].init.method).toBe('PUT');
    expect(new Headers(calls[0].init.headers).get('If-None-Match')).toBe('*');
    expect(problemFrom(error)).toStrictEqual({
      ruleId: null,
      message:
        'Another device just added an automation with this name. Try again.',
    });
  });
});

describe('localRules', () => {
  afterEach(() => vi.unstubAllGlobals());

  it('keeps automations across a reload', async () => {
    const store = new Map<string, string>();
    vi.stubGlobal('localStorage', {
      getItem: (key: string) => store.get(key) ?? null,
      setItem: (key: string, value: string) => void store.set(key, value),
    });
    const automation = {id: 'lights', name: 'Lights', rules: []};
    await localRules.put(automation);
    const ids = () => localRules.initial()?.doc.automations.map(a => a.id);
    expect(ids()).toStrictEqual(['water-fern', 'lights']);
    await localRules.remove('water-fern');
    expect(ids()).toStrictEqual(['lights']);
  });
});
