import type {PointerEvent} from 'react';

import {Button} from '@/components/ui/button.tsx';
import {
  Card,
  CardContent,
  CardHeader,
  CardTitle,
} from '@/components/ui/card.tsx';

import {fmtTime} from './readings.ts';
import {PartStrips} from './PartStrips.tsx';
import type {Part, ReadingValue} from './types.ts';

export function RoutinePanel({
  name,
  parts,
  from,
  to,
  cursor,
  setCursor,
  pending,
  commit,
}: {
  name: string;
  parts: Part[];
  from: number;
  to: number;
  cursor: number | null;
  setCursor: (t: number | null) => void;
  pending: string | null;
  commit: (
    partId: string,
    metricId: string,
    value: ReadingValue,
  ) => Promise<void>;
}) {
  const place = (event: PointerEvent<HTMLDivElement>) => {
    const rect = event.currentTarget.getBoundingClientRect();
    const ratio = Math.max(
      0,
      Math.min(1, (event.clientX - rect.left) / rect.width),
    );
    setCursor(ratio > 0.985 ? null : from + ratio * (to - from));
  };
  const ratio =
    cursor === null
      ? 1
      : Math.max(0, Math.min(1, (cursor - from) / (to - from)));
  return (
    <Card>
      <CardHeader className="pb-2">
        <CardTitle className="text-lg">{name}</CardTitle>
      </CardHeader>
      <CardContent>
        {parts.map(part => (
          <PartStrips
            key={part.id}
            part={part}
            from={from}
            to={to}
            cursor={cursor}
            disabled={pending !== null}
            commit={commit}
          />
        ))}
        <div className="mt-3 space-y-2">
          <div className="flex justify-between pl-0 font-mono text-[11px] text-muted-foreground">
            <span>{fmtTime(from, to - from)}</span>
            <span>{cursor === null ? 'Now' : fmtTime(cursor, to - from)}</span>
            <span>{fmtTime(to, to - from)}</span>
          </div>
          <div
            role="slider"
            tabIndex={0}
            aria-label={`History cursor for ${name}`}
            aria-valuemin={Math.floor(from)}
            aria-valuemax={Math.ceil(to)}
            aria-valuenow={Math.round(cursor ?? to)}
            aria-valuetext={
              cursor === null ? 'Now' : new Date(cursor).toLocaleString()
            }
            className="relative h-6 cursor-ew-resize touch-pan-y rounded-md bg-muted/40 focus-visible:outline-2 focus-visible:outline-ring"
            onPointerDown={event => {
              event.currentTarget.setPointerCapture(event.pointerId);
              place(event);
            }}
            onPointerMove={event => {
              if (
                event.buttons === 1 &&
                event.currentTarget.hasPointerCapture(event.pointerId)
              )
                place(event);
            }}
            onKeyDown={event => {
              const step = (to - from) / 100;
              if (event.key === 'End') setCursor(null);
              else if (event.key === 'Home') setCursor(from);
              else if (event.key === 'ArrowLeft')
                setCursor(Math.max(from, (cursor ?? to) - step));
              else if (event.key === 'ArrowRight') {
                const next = (cursor ?? to) + step;
                setCursor(next >= to ? null : next);
              } else return;
              event.preventDefault();
            }}
          >
            <div
              className="pointer-events-none absolute inset-y-0 w-0.5 bg-primary"
              style={{left: `${ratio * 100}%`}}
            />
            <div
              className="pointer-events-none absolute top-1/2 size-3 -translate-x-1/2 -translate-y-1/2 rounded-full border-2 border-primary bg-background"
              style={{left: `${ratio * 100}%`}}
            />
          </div>
          {cursor !== null && (
            <Button variant="ghost" size="sm" onClick={() => setCursor(null)}>
              Return to now
            </Button>
          )}
        </div>
      </CardContent>
    </Card>
  );
}
