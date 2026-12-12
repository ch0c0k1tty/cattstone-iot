import {describe, expect, it} from 'vitest';

import {
  clamp,
  formatTime,
  present,
  sortedHistory,
  valueAt,
} from './readings.ts';
import type {Metric} from './types.ts';

const HOUR_MS = 60 * 60_000;

function metric(history: Metric['history']): Metric {
  return {id: 'm', label: 'M', kind: 'reading', value: null, history};
}

describe('formatTime', () => {
  const time = new Date(2026, 0, 1, 14, 30).getTime();

  it('shows minutes for a range of an hour', () => {
    expect(formatTime(time, HOUR_MS)).toMatch(/30/);
  });

  it('shows only the hour for longer ranges', () => {
    expect(formatTime(time, 6 * HOUR_MS)).not.toMatch(/30/);
  });
});

describe('present', () => {
  it('shows a number with its unit', () => {
    expect(present(42, '%')).toBe('42 %');
  });

  it('shows a number without a unit', () => {
    expect(present(42)).toBe('42');
  });

  it('shows a switch as On or Off', () => {
    expect(present(true)).toBe('On');
    expect(present(false)).toBe('Off');
  });

  it('shows a missing value as a dash', () => {
    expect(present(null, '%')).toBe('—');
  });
});

describe('sortedHistory', () => {
  it('puts the oldest point first', () => {
    const sorted = sortedHistory(
      metric([
        {at: '2026-01-01T12:00:00Z', value: 2},
        {at: '2026-01-01T11:00:00Z', value: 1},
      ]),
    );
    expect(sorted.map(point => point.value)).toEqual([1, 2]);
  });
});

describe('valueAt', () => {
  const history = metric([
    {at: '2026-01-01T11:00:00Z', value: 1},
    {at: '2026-01-01T12:00:00Z', value: 2},
  ]);

  it('gives the latest value at or before the time', () => {
    const time = Date.parse('2026-01-01T11:30:00Z');
    expect(valueAt(history, time)).toBe(1);
  });

  it('gives null before the first reading', () => {
    const time = Date.parse('2026-01-01T10:00:00Z');
    expect(valueAt(history, time)).toBeNull();
  });
});

describe('clamp', () => {
  it('keeps a value inside the range', () => {
    expect(clamp(-5, 0, 100)).toBe(0);
    expect(clamp(50, 0, 100)).toBe(50);
    expect(clamp(150, 0, 100)).toBe(100);
  });
});
