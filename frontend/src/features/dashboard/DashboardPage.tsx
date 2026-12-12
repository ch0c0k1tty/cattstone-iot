import {AlertTriangle} from 'lucide-react';

import {Notice} from '@/components/Notice.tsx';
import {PageHeader} from '@/components/PageHeader.tsx';
import {Render} from '@/components/Render.tsx';
import {
  Card,
  CardContent,
  CardHeader,
  CardTitle,
} from '@/components/ui/card.tsx';
import {HUB_MODE} from '@/features/hub/token.ts';
import {cn} from '@/lib/utils.ts';

import {useFaults} from './use-faults.ts';
import {type HealthStatus, useHubHealth} from './use-hub-health.ts';

const HEALTH: Record<
  HealthStatus,
  {title: string; detail: string; render: string; colors: string}
> = {
  ok: {
    title: 'Hub is online',
    detail: 'Connected and healthy',
    render: 'hub-on',
    colors: 'bg-primary text-primary-foreground',
  },
  error: {
    title: 'Hub is offline',
    detail: 'Cannot reach hub',
    render: 'hub-off',
    colors: 'border-destructive/20 bg-destructive/10 text-destructive',
  },
  unknown: {
    title: 'Checking…',
    detail: 'Initializing…',
    render: 'hub-off',
    colors: 'bg-muted text-muted-foreground',
  },
};

export function DashboardPage() {
  return (
    <div className="space-y-6">
      <PageHeader
        title="Dashboard"
        description="Monitor your space, builds, and sensor readings."
      />
      {HUB_MODE && <HubOverview />}
    </div>
  );
}

function HubOverview() {
  const health = useHubHealth();
  const {faults, failed} = useFaults();
  return (
    <>
      <HubHealth status={health} />
      <Card>
        <CardHeader>
          <CardTitle className="flex items-center gap-2">
            {(failed || (faults?.length ?? 0) > 0) && (
              <AlertTriangle className="size-5 text-destructive" />
            )}
            Issues
          </CardTitle>
        </CardHeader>
        <CardContent>
          <FaultList faults={faults} failed={failed} />
        </CardContent>
      </Card>
    </>
  );
}

function HubHealth({status}: {status: HealthStatus}) {
  const {title, detail, render, colors} = HEALTH[status];
  return (
    <div
      className={cn(
        'flex items-center gap-3 rounded-lg border px-4 py-3',
        colors,
      )}
    >
      <Render name={render} />
      <div>
        <div className="text-sm font-medium">{title}</div>
        <div className="text-xs opacity-75">{detail}</div>
      </div>
    </div>
  );
}

function FaultList({
  faults,
  failed,
}: {
  faults: string[] | null;
  failed: boolean;
}) {
  if (failed) {
    return (
      <Notice tone="destructive">Could not load issues from the hub.</Notice>
    );
  }
  if (faults === null) {
    return (
      <p role="status" className="text-sm text-muted-foreground">
        Loading…
      </p>
    );
  }
  if (faults.length === 0) {
    return <p className="text-sm text-muted-foreground">No issues found 🎉</p>;
  }
  return (
    <ul className="space-y-2">
      {faults.map((fault, index) => (
        <li key={index} className="flex gap-2 text-sm">
          <span className="text-destructive">•</span>
          <span>{fault}</span>
        </li>
      ))}
    </ul>
  );
}
