import type {KeyboardEvent, PointerEvent} from 'react';

import {Button} from '@/components/ui/button.tsx';
import {
  Card,
  CardContent,
  CardHeader,
  CardTitle,
} from '@/components/ui/card.tsx';
import {cn} from '@/lib/utils.ts';

import {clamp, formatTime} from './readings.ts';
import {PartStrips} from './PartStrips.tsx';
import type {Part, SetControl} from './types.ts';

/** A routine's parts, with a history cursor shared by all their strips. */
export function RoutinePanel({
  name,
  parts,
  from,
  to,
  cursor,
  setCursor,
  disabled,
  commit,
}: {
  name: string;
  parts: Part[];
  from: number;
  to: number;
  cursor: number | null;
  setCursor: (time: number | null) => void;
  disabled: boolean;
  commit: SetControl;
}) {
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
            disabled={disabled}
            commit={commit}
          />
        ))}
        <HistoryCursor
          name={name}
          from={from}
          to={to}
          cursor={cursor}
          setCursor={setCursor}
        />
      </CardContent>
    </Card>
  );
}

/**
 * A slider over the strips' time range. Its right end, and null, mean now,
 * where the strips show live controls.
 */
function HistoryCursor({
  name,
  from,
  to,
  cursor,
  setCursor,
}: {
  name: string;
  from: number;
  to: number;
  cursor: number | null;
  setCursor: (time: number | null) => void;
}) {
  const range = to - from;
  const ratio = cursor === null ? 1 : clamp((cursor - from) / range, 0, 1);

  const place = (event: PointerEvent<HTMLDivElement>) => {
    const rect = event.currentTarget.getBoundingClientRect();
    const at = clamp((event.clientX - rect.left) / rect.width, 0, 1);
    // The last stretch snaps to now, so it's easy to drag back to.
    setCursor(at > 0.985 ? null : from + at * range);
  };

  const step = (event: KeyboardEvent) => {
    const now = cursor ?? to;
    const stepMs = range / 100;
    if (event.key === 'End') setCursor(null);
    else if (event.key === 'Home') setCursor(from);
    else if (event.key === 'ArrowLeft') setCursor(Math.max(from, now - stepMs));
    else if (event.key === 'ArrowRight') {
      setCursor(now + stepMs >= to ? null : now + stepMs);
    } else return;
    event.preventDefault();
  };

  return (
    <div className="mt-3 space-y-2">
      <div
        className={cn(
          'flex justify-between',
          'font-mono text-[11px] text-muted-foreground',
        )}
      >
        <span>{formatTime(from, range)}</span>
        <span>{cursor === null ? 'Now' : formatTime(cursor, range)}</span>
        <span>{formatTime(to, range)}</span>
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
        className={cn(
          'relative h-6 cursor-ew-resize touch-pan-y rounded-md bg-muted/40',
          'focus-visible:outline-2 focus-visible:outline-ring',
        )}
        onPointerDown={event => {
          event.currentTarget.setPointerCapture(event.pointerId);
          place(event);
        }}
        onPointerMove={event => {
          const dragging =
            event.buttons === 1 &&
            event.currentTarget.hasPointerCapture(event.pointerId);
          if (dragging) place(event);
        }}
        onKeyDown={step}
      >
        <div
          className="pointer-events-none absolute inset-y-0"
          style={{left: `${ratio * 100}%`}}
        >
          <div className="h-full w-0.5 bg-primary" />
          <div
            className={cn(
              'absolute top-1/2 left-px size-3 -translate-1/2 rounded-full',
              'border-2 border-primary bg-background',
            )}
          />
        </div>
      </div>
      {cursor !== null && (
        <Button variant="ghost" size="sm" onClick={() => setCursor(null)}>
          Return to now
        </Button>
      )}
    </div>
  );
}
