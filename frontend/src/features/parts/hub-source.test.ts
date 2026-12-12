import {afterEach, beforeEach, describe, expect, it, vi} from 'vitest';

import {setHubToken} from '@/features/hub/token.ts';
import {stubBrowser, stubFetch} from '@/test/hub-stubs.ts';

import {createHubPartsSource} from './hub-source.ts';

const SPACE = {
  generatedAt: '2026-01-01T12:00:00Z',
  hub: {hubId: 'hub-1', name: 'Kitchen hub'},
  buds: [
    {id: 'bud-1', name: 'Shelf bud', online: true, partIds: ['soil', 'pump']},
  ],
  parts: [
    {
      id: 'soil',
      name: 'Soil',
      kind: 'sensor',
      partTypeId: 'soil_moisture',
      budId: 'bud-1',
      online: true,
      buildIds: ['fern'],
      readings: [{property: 'moisture', value: 42, unit: '%', reason: null}],
      actorState: null,
    },
    {
      id: 'pump',
      name: 'Pump',
      kind: 'actor',
      partTypeId: 'water-pump',
      budId: 'bud-1',
      online: false,
      buildIds: [],
      readings: [],
      actorState: {
        desired: 'off',
        reported: 'off',
        pending: false,
        safeState: 'off',
        maxRunSeconds: 30,
      },
    },
  ],
  builds: [{id: 'fern', name: 'Fern', partIds: ['soil', 'pump']}],
  faults: [{message: 'Pump is offline.'}],
};

const HISTORY = {
  points: [{at: '2026-01-01T11:00:00Z', value: 40, source: 'person'}],
};

describe('createHubPartsSource', () => {
  beforeEach(() => {
    stubBrowser();
    setHubToken('token-for-tests');
  });
  afterEach(() => vi.unstubAllGlobals());

  it('turns the hub space into a snapshot', async () => {
    stubFetch(url => ({
      status: 200,
      body: url.startsWith('/api/v1/space') ? SPACE : HISTORY,
    }));
    const snapshot = await createHubPartsSource().getSnapshot();

    const [soil, pump] = snapshot.parts;
    expect(soil).toMatchObject({
      type: 'Soil moisture',
      status: 'online',
      usedBy: ['Fern'],
    });
    expect(soil.metrics[0]).toMatchObject({
      label: 'Moisture',
      value: 42,
      format: 'level',
      max: 100,
    });
    expect(soil.metrics[0].history).toEqual([
      {at: '2026-01-01T11:00:00Z', value: 40},
    ]);
    expect(pump).toMatchObject({type: 'Water pump', status: 'offline'});
    expect(pump.metrics[0]).toMatchObject({id: 'power', writable: true});
    expect(pump.metrics[0].history[0].source).toBe('person');

    expect(snapshot.buds[0].fallbackActions).toEqual([
      'Turn pump off if the hub connection is lost',
      'Limit pump to 30 seconds per run',
    ]);
    expect(snapshot.routines).toEqual([
      {id: 'fern', name: 'Fern', partIds: ['soil', 'pump']},
    ]);
    expect(snapshot.notices).toEqual(['Pump is offline.']);
  });

  it("shows a part with no history when its history doesn't load", async () => {
    stubFetch(url =>
      url.startsWith('/api/v1/space')
        ? {status: 200, body: SPACE}
        : {status: 500, body: {}},
    );
    const snapshot = await createHubPartsSource().getSnapshot();
    expect(snapshot.parts[0].metrics[0].history).toEqual([]);
  });

  it('explains why the bud refused a command', async () => {
    stubFetch(() => ({
      status: 200,
      body: {id: 'c1', status: 'failed', reason: 'bud_offline'},
    }));
    await expect(
      createHubPartsSource().setControl('pump', 'power', 'off'),
    ).rejects.toThrow('The bud went offline before it confirmed.');
  });
});
