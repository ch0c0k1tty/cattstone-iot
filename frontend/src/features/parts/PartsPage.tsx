import {useMemo, useState} from 'react';
import {AlertTriangle, CircleHelp, RefreshCw} from 'lucide-react';

import {EmptyState} from '@/components/EmptyState.tsx';
import {Notice} from '@/components/Notice.tsx';
import {PageHeader} from '@/components/PageHeader.tsx';
import {Button} from '@/components/ui/button.tsx';
import {HUB_MODE} from '@/features/hub/token.ts';

import {createDemoPartsSource} from './demo-source.ts';
import {createHubPartsSource} from './hub-source.ts';
import {RANGES, toMs} from './readings.ts';
import {Network} from './Network.tsx';
import {RoutinePanel} from './RoutinePanel.tsx';
import type {Part, PartsDataSource} from './types.ts';
import {useParts} from './use-parts.ts';

// One instance for the page's lifetime. Passing another source is all it takes
// to show other data.
const demoSource = createDemoPartsSource();
const defaultSource: PartsDataSource = HUB_MODE
  ? createHubPartsSource()
  : demoSource;

const DEFAULT_MINUTES = 1440;

export function PartsPage({
  source = defaultSource,
}: {
  source?: PartsDataSource;
}) {
  const {data, loading, error, pending, refresh, setControl} = useParts(source);
  const [minutes, setMinutes] = useState<number>(DEFAULT_MINUTES);
  const [cursor, setCursor] = useState<number | null>(null);
  const [to] = useState(() => (data ? toMs(data.updatedAt) : Date.now()));
  const from = to - minutes * 60_000;
  const partsById = useMemo(
    () => new Map(data?.parts.map(part => [part.id, part]) ?? []),
    [data],
  );

  return (
    <section className="space-y-6" aria-label="Parts">
      <PageHeader
        title="Parts"
        description="Readings, controls, and connections in your space."
      >
        <div className="flex items-center gap-2">
          <div className="flex gap-1" role="group" aria-label="History range">
            {RANGES.map(range => (
              <Button
                key={range.minutes}
                size="sm"
                variant={range.minutes === minutes ? 'secondary' : 'outline'}
                aria-pressed={range.minutes === minutes}
                onClick={() => {
                  setMinutes(range.minutes);
                  setCursor(null);
                }}
              >
                {range.label}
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
      </PageHeader>
      {error && (
        <Notice tone="destructive" icon={AlertTriangle}>
          {error}
        </Notice>
      )}
      {loading && !data ? (
        <EmptyState role="status">Loading parts…</EmptyState>
      ) : !data ? (
        <EmptyState>No hub data available. Check your data source.</EmptyState>
      ) : (
        <>
          {source === demoSource && (
            <Notice tone="muted" icon={CircleHelp}>
              Demo data — commands change only the in-memory example, not
              physical hardware.
            </Notice>
          )}
          {data.notices?.map((notice, index) => (
            <Notice key={index} icon={AlertTriangle}>
              {notice}
            </Notice>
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
              disabled={pending !== null}
              commit={setControl}
            />
          ))}
          {!data.routines.length && (
            <EmptyState className="border-dashed text-center">
              No builds have parts yet.
            </EmptyState>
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
