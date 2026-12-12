import {useMemo, useState} from 'react';
import {AlertTriangle, CircleHelp, RefreshCw} from 'lucide-react';

import {Button} from '@/components/ui/button.tsx';
import {HUB_MODE} from '@/features/hub/token.ts';

import {createDemoPartsSource} from './demo-source.ts';
import {createHubPartsSource} from './hub-source.ts';
import {RANGES, toMs} from './readings.ts';
import {Network} from './Network.tsx';
import {RoutinePanel} from './RoutinePanel.tsx';
import type {Part, PartsDataSource} from './types.ts';
import {useParts} from './use-parts.ts';

// Stable instance: swapping this prop is all that's needed to connect a real provider.
const demoSource = createDemoPartsSource();
const defaultSource: PartsDataSource = HUB_MODE
  ? createHubPartsSource()
  : demoSource;

export function PartsPage({
  source = defaultSource,
}: {
  source?: PartsDataSource;
}) {
  const {data, loading, error, pending, refresh, setControl} = useParts(source);
  const [minutes, setMinutes] = useState<number>(1440);
  const [cursor, setCursor] = useState<number | null>(null);
  const [to] = useState(() => (data ? toMs(data.updatedAt) : Date.now()));
  const from = to - minutes * 60_000;
  const partsById = useMemo(
    () => new Map(data?.parts.map(part => [part.id, part]) ?? []),
    [data],
  );

  return (
    <section className="space-y-6" aria-label="Parts">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div>
          <h1 className="text-3xl font-semibold tracking-tight">Parts</h1>
          <p className="mt-1 text-sm text-muted-foreground">
            Readings, controls, and connections in your space.
          </p>
        </div>
        <div className="flex items-center gap-2">
          <div className="flex gap-1" role="group" aria-label="History range">
            {RANGES.map(r => (
              <Button
                key={r}
                size="sm"
                variant={r === minutes ? 'secondary' : 'outline'}
                aria-pressed={r === minutes}
                onClick={() => {
                  setMinutes(r);
                  setCursor(null);
                }}
              >
                {r === 60 ? '1 hour' : r === 360 ? '6 hours' : '1 day'}
              </Button>
            ))}
          </div>
          <Button
            size="icon"
            variant="ghost"
            aria-label="Refresh parts"
            onClick={() => void refresh()}
          >
            <RefreshCw className="size-4" />
          </Button>
        </div>
      </div>
      {error && (
        <div
          role="alert"
          className="flex gap-2 rounded-lg border border-destructive/40 p-3 text-sm text-destructive"
        >
          <AlertTriangle className="size-4 shrink-0" />
          {error}
        </div>
      )}
      {loading && !data ? (
        <div
          role="status"
          className="rounded-lg border p-8 text-muted-foreground"
        >
          Loading parts…
        </div>
      ) : !data ? (
        <div className="rounded-lg border p-8 text-muted-foreground">
          No hub data available. Check your data source.
        </div>
      ) : (
        <>
          {source === demoSource && (
            <div className="flex items-center gap-2 rounded-lg border bg-muted/30 p-3 text-sm text-muted-foreground">
              <CircleHelp className="size-4" />
              Demo data — commands change only the in-memory example, not
              physical hardware.
            </div>
          )}
          {data.notices?.map((notice, index) => (
            <div
              key={index}
              className="flex items-center gap-2 rounded-lg border p-3 text-sm"
            >
              <AlertTriangle className="size-4" />
              {notice}
            </div>
          ))}
          <Network data={data} />
          {data.routines.map(routine => (
            <RoutinePanel
              key={routine.id}
              name={routine.name}
              parts={routine.partIds
                .map(id => partsById.get(id))
                .filter((p): p is Part => Boolean(p))}
              from={from}
              to={to}
              cursor={cursor}
              setCursor={setCursor}
              pending={pending}
              commit={setControl}
            />
          ))}
          {!data.routines.length && (
            <div className="rounded-lg border border-dashed p-8 text-center text-sm text-muted-foreground">
              No builds have parts yet.
            </div>
          )}
          <p className="text-xs text-muted-foreground">
            Last snapshot: {new Date(data.updatedAt).toLocaleString()}.
            Historical values are read-only.
          </p>
        </>
      )}
    </section>
  );
}
