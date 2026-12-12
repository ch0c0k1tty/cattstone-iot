import type {HistoryPoint, Metric, ReadingValue} from './types.ts';

/** The history ranges a person can pick. */
export const RANGES = [
  {minutes: 60, label: '1 hour'},
  {minutes: 360, label: '6 hours'},
  {minutes: 1440, label: '1 day'},
] as const;

/** Shows minutes only for ranges of an hour or less. */
export function formatTime(time: number, rangeMs: number) {
  return new Date(time).toLocaleTimeString([], {
    hour: 'numeric',
    ...(rangeMs <= 60 * 60_000 ? {minute: '2-digit'} : {}),
  });
}

export function toMs(at: string) {
  return new Date(at).getTime();
}

/** A reading as a person reads it, such as `42 %` or `On`. */
export function present(value: ReadingValue, unit?: string) {
  if (value === null) return '—';
  if (typeof value === 'boolean') return value ? 'On' : 'Off';
  return unit ? `${value} ${unit}` : `${value}`;
}

/** The metric's history, oldest first. */
export function sortedHistory(metric: Metric): HistoryPoint[] {
  return [...metric.history].sort((a, b) => toMs(a.at) - toMs(b.at));
}

/** The value the metric held at `time`, or null before its first reading. */
export function valueAt(metric: Metric, time: number): ReadingValue {
  const before = sortedHistory(metric).filter(p => toMs(p.at) <= time);
  return before.at(-1)?.value ?? null;
}

export function clamp(value: number, min: number, max: number) {
  return Math.max(min, Math.min(max, value));
}
