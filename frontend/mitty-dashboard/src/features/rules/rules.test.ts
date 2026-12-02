import {describe, expect, it} from 'vitest';

import {durationSeconds, formatDuration} from './format.ts';
import {changePart} from './phrasebook.ts';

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
