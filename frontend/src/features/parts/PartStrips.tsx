import {useState} from 'react';
import {ChevronDown, ChevronRight} from 'lucide-react';

import {Control} from './Control.tsx';
import {present, valueAt} from './readings.ts';
import {MetricStrip} from './MetricStrip.tsx';
import {PartIcon} from './PartIcon.tsx';
import {Status} from './Status.tsx';
import type {Part, ReadingValue} from './types.ts';

export function PartStrips({
  part,
  from,
  to,
  cursor,
  disabled,
  commit,
}: {
  part: Part;
  from: number;
  to: number;
  cursor: number | null;
  disabled: boolean;
  commit: (
    partId: string,
    metricId: string,
    value: ReadingValue,
  ) => Promise<void>;
}) {
  const [expanded, setExpanded] = useState(false);
  return (
    <div className="border-b py-3 last:border-b-0">
      <div className="grid gap-x-4 gap-y-2 lg:grid-cols-[190px_minmax(0,1fr)]">
        <div className="flex items-start gap-2">
          <PartIcon part={part} />
          <div className="min-w-0">
            <button
              className="inline-flex items-center gap-1 text-left font-medium hover:underline"
              onClick={() => setExpanded(!expanded)}
              aria-expanded={expanded}
            >
              {expanded ? (
                <ChevronDown className="size-3.5 shrink-0" />
              ) : (
                <ChevronRight className="size-3.5 shrink-0" />
              )}
              <span className="break-words">{part.name}</span>
            </button>
            <div>
              <Status status={part.status} />
            </div>
          </div>
        </div>
        <div className="space-y-2">
          {part.metrics.map(metric => (
            <div
              key={metric.id}
              className="grid items-center gap-2 sm:grid-cols-[90px_minmax(0,1fr)_135px]"
            >
              <div className="text-xs text-muted-foreground">
                {metric.label}
              </div>
              <MetricStrip metric={metric} from={from} to={to} />
              <div className="justify-self-end text-right">
                {cursor !== null ? (
                  <span className="font-mono text-sm text-muted-foreground tabular-nums">
                    {present(valueAt(metric, cursor), metric.unit)}
                  </span>
                ) : (
                  <Control
                    part={part}
                    metric={metric}
                    disabled={disabled || part.status !== 'online'}
                    commit={commit}
                  />
                )}
              </div>
            </div>
          ))}
        </div>
      </div>
      {expanded && (
        <div className="mt-3 rounded-lg bg-muted/50 p-3 text-xs text-muted-foreground lg:ml-[206px]">
          <div className="font-medium text-foreground">{part.type}</div>
          <div>
            Connected to {part.nodeId} · {part.socket}
          </div>
          <div>Used by: {part.usedBy.join(', ') || 'No builds'}</div>
          {part.description && <p className="mt-1">{part.description}</p>}
        </div>
      )}
    </div>
  );
}
