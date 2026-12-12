import type {Metric, ReadingValue} from './types.ts';

export const RANGES = [60, 360, 1440] as const;
export const fmtTime = (time: number, range: number) =>
  new Date(time).toLocaleTimeString([], {
    hour: 'numeric',
    ...(range <= 60 ? {minute: '2-digit' as const} : {}),
  });
export const toMs = (at: string) => new Date(at).getTime();
export const present = (value: ReadingValue, unit?: string) =>
  value === null
    ? '—'
    : typeof value === 'boolean'
      ? value
        ? 'On'
        : 'Off'
      : `${value}${unit ? ` ${unit}` : ''}`;

export function valueAt(metric: Metric, time: number): ReadingValue {
  const points = [...metric.history].sort((a, b) => toMs(a.at) - toMs(b.at));
  return points.filter(point => toMs(point.at) <= time).at(-1)?.value ?? null;
}
