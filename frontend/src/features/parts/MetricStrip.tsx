import {clamp, sortedHistory, toMs} from './readings.ts';
import type {HistoryPoint, Metric} from './types.ts';

// The strip draws in a 1000 × 100 box that stretches to fit its row.
const WIDTH = 1000;

type NumericPoint = HistoryPoint & {value: number};

/**
 * A metric's history between `from` and `to`. Moments draw as ticks, controls
 * as bands where they left their usual value, and numbers as a line.
 */
export function MetricStrip({
  metric,
  from,
  to,
}: {
  metric: Metric;
  from: number;
  to: number;
}) {
  const points = sortedHistory(metric);
  // The value at `from` is the last one before it, so it starts the window.
  const lastBefore = points.filter(p => toMs(p.at) < from).at(-1);
  const inWindow = [
    ...(lastBefore ? [{...lastBefore, at: new Date(from).toISOString()}] : []),
    ...points.filter(p => toMs(p.at) >= from && toMs(p.at) <= to),
  ];
  const x = (at: number) =>
    clamp(((at - from) / (to - from)) * WIDTH, 0, WIDTH);
  const numeric = inWindow.filter(
    (p): p is NumericPoint => typeof p.value === 'number',
  );

  let content;
  if (metric.kind === 'moment' || metric.format === 'ticks') {
    content = <Ticks points={inWindow} x={x} />;
  } else if (metric.kind === 'control' || metric.format === 'band') {
    content = <Bands metric={metric} points={inWindow} x={x} to={to} />;
  } else if (numeric.length) {
    content = <Line metric={metric} points={numeric} x={x} />;
  } else {
    content = <Baseline opacity=".25" strokeDasharray="6 8" />;
  }

  return (
    <svg
      viewBox={`0 0 ${WIDTH} 100`}
      preserveAspectRatio="none"
      aria-hidden="true"
      className="h-10 w-full overflow-visible"
    >
      {content}
    </svg>
  );
}

function Baseline(props: {opacity: string; strokeDasharray?: string}) {
  return (
    <line x1="0" x2={WIDTH} y1="50" y2="50" stroke="currentColor" {...props} />
  );
}

function Ticks({
  points,
  x,
}: {
  points: HistoryPoint[];
  x: (at: number) => number;
}) {
  return (
    <>
      <Baseline opacity=".18" />
      {points
        .filter(p => p.value !== null)
        .map((p, i) => (
          <rect
            key={i}
            x={x(toMs(p.at))}
            y="12"
            width="4"
            height="76"
            rx="2"
            className="fill-slate-500"
          />
        ))}
    </>
  );
}

function Bands({
  metric,
  points,
  x,
  to,
}: {
  metric: Metric;
  points: HistoryPoint[];
  x: (at: number) => number;
  to: number;
}) {
  const away = (value: HistoryPoint['value']) =>
    value !== null &&
    value !== metric.usual &&
    value !== 'off' &&
    value !== false &&
    value !== 0;
  return (
    <>
      <rect
        x="0"
        y="35"
        width={WIDTH}
        height="30"
        rx="8"
        className="fill-muted"
      />
      {points.map((point, i) => {
        if (!away(point.value)) return null;
        const begin = x(toMs(point.at));
        const next = points[i + 1];
        const end = x(next ? toMs(next.at) : to);
        return (
          <rect
            key={i}
            x={begin}
            y="35"
            width={Math.max(3, end - begin)}
            height="30"
            rx="3"
            className={
              point.source === 'person' ? 'fill-cyan-500' : 'fill-blue-400'
            }
          />
        );
      })}
    </>
  );
}

function Line({
  metric,
  points,
  x,
}: {
  metric: Metric;
  points: NumericPoint[];
  x: (at: number) => number;
}) {
  const thresholds = metric.thresholds ?? [];
  const values = [...points, ...thresholds].map(p => p.value);
  const lo = metric.min ?? Math.min(...values);
  const hi = metric.max ?? Math.max(...values);
  const span = Number.isFinite(hi - lo) ? Math.max(hi - lo, 1) : 1;
  const y = (value: number) =>
    90 - ((value - (Number.isFinite(lo) ? lo : 0)) / span) * 80;

  // The line carries the last reading on to the right edge.
  const coordinates = [
    ...points.map(p => `${x(toMs(p.at))},${y(p.value)}`),
    `${WIDTH},${y(points.at(-1)!.value)}`,
  ].join(' ');

  return (
    <>
      {thresholds.map((threshold, i) => (
        <line
          key={i}
          x1="0"
          x2={WIDTH}
          y1={y(threshold.value)}
          y2={y(threshold.value)}
          stroke="currentColor"
          opacity=".35"
          strokeDasharray="8 8"
        >
          <title>
            {threshold.label}: {threshold.value}
          </title>
        </line>
      ))}
      {metric.format === 'level' && (
        <polygon
          points={`0,100 ${coordinates} ${WIDTH},100`}
          className="fill-emerald-500/15"
        />
      )}
      <polyline
        points={coordinates}
        fill="none"
        stroke="currentColor"
        strokeWidth="2.5"
        vectorEffect="non-scaling-stroke"
        className="text-emerald-600 dark:text-emerald-400"
      />
    </>
  );
}
