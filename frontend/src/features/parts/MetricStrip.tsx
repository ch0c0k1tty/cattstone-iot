import {toMs} from './readings.ts';
import type {Metric} from './types.ts';

/** Graph rendering is local presentation logic; it doesn't know anything about the hub API. */
export function MetricStrip({
  metric,
  from,
  to,
}: {
  metric: Metric;
  from: number;
  to: number;
}) {
  const points = [...metric.history].sort((a, b) => toMs(a.at) - toMs(b.at));
  const lastBefore = points.filter(p => toMs(p.at) < from).at(-1);
  const windowPoints = [
    ...(lastBefore ? [{...lastBefore, at: new Date(from).toISOString()}] : []),
    ...points.filter(p => toMs(p.at) >= from && toMs(p.at) <= to),
  ];
  const x = (t: number) =>
    Math.max(0, Math.min(1000, ((t - from) / (to - from)) * 1000));
  const numeric = windowPoints.filter(
    (p): p is typeof p & {value: number} => typeof p.value === 'number',
  );
  const lo =
    metric.min ??
    Math.min(
      ...numeric.map(p => p.value),
      ...(metric.thresholds ?? []).map(p => p.value),
    );
  const hi =
    metric.max ??
    Math.max(
      ...numeric.map(p => p.value),
      ...(metric.thresholds ?? []).map(p => p.value),
    );
  const span = Number.isFinite(hi - lo) ? Math.max(hi - lo, 1) : 1;
  const y = (value: number) =>
    90 - ((value - (Number.isFinite(lo) ? lo : 0)) / span) * 80;
  const band = metric.kind === 'control' || metric.format === 'band';
  const ticks = metric.kind === 'moment' || metric.format === 'ticks';

  return (
    <svg
      viewBox="0 0 1000 100"
      preserveAspectRatio="none"
      aria-hidden="true"
      className="h-10 w-full overflow-visible"
    >
      {ticks ? (
        <>
          <line
            x1="0"
            x2="1000"
            y1="50"
            y2="50"
            stroke="currentColor"
            opacity=".18"
          />
          {windowPoints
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
      ) : band ? (
        <>
          <rect
            x="0"
            y="35"
            width="1000"
            height="30"
            rx="8"
            className="fill-muted"
          />
          {windowPoints.map((point, i) => {
            const begin = x(toMs(point.at));
            const end = x(
              i + 1 < windowPoints.length ? toMs(windowPoints[i + 1].at) : to,
            );
            const active =
              point.value !== null &&
              point.value !== metric.usual &&
              point.value !== 'off' &&
              point.value !== false &&
              point.value !== 0;
            return active ? (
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
            ) : null;
          })}
        </>
      ) : numeric.length ? (
        <>
          {metric.thresholds?.map((threshold, i) => (
            <line
              key={i}
              x1="0"
              x2="1000"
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
              points={`0,100 ${numeric.map(p => `${x(toMs(p.at))},${y(p.value)}`).join(' ')} 1000,${y(numeric.at(-1)!.value)} 1000,100`}
              className="fill-emerald-500/15"
            />
          )}
          <polyline
            points={[
              ...numeric.map(p => `${x(toMs(p.at))},${y(p.value)}`),
              `1000,${y(numeric.at(-1)!.value)}`,
            ].join(' ')}
            fill="none"
            stroke="currentColor"
            strokeWidth="2.5"
            vectorEffect="non-scaling-stroke"
            className="text-emerald-600 dark:text-emerald-400"
          />
        </>
      ) : (
        <line
          x1="0"
          x2="1000"
          y1="50"
          y2="50"
          stroke="currentColor"
          strokeDasharray="6 8"
          opacity=".25"
        />
      )}
    </svg>
  );
}
