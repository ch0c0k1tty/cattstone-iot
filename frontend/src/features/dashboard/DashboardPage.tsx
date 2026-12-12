import {useEffect, useState} from 'react';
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
import {hubRequest} from '@/features/hub/request.ts';
import {HUB_MODE} from '@/features/hub/token.ts';
import {cn} from '@/lib/utils.ts';

// 'unknown' until the first health check answers.
type HealthStatus = 'ok' | 'error' | 'unknown';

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

interface WireFaults {
  items: Array<{message: string}>;
}

export function DashboardPage() {
  const [healthStatus, setHealthStatus] = useState<HealthStatus>('unknown');
  // null until the first response, so a refresh keeps the current list on
  // screen.
  const [faults, setFaults] = useState<string[] | null>(null);
  const [faultsFailed, setFaultsFailed] = useState(false);

  // Poll health status
  useEffect(() => {
    if (!HUB_MODE) return;

    async function checkHealth() {
      try {
        const response = await fetch('/health');
        if (response.ok) {
          const data = (await response.json()) as {status: string};
          setHealthStatus(data.status === 'ok' ? 'ok' : 'error');
        } else {
          setHealthStatus('error');
        }
      } catch {
        setHealthStatus('error');
      }
    }

    checkHealth();
    const interval = setInterval(checkHealth, 5000);
    return () => clearInterval(interval);
  }, []);

  // Poll faults
  useEffect(() => {
    if (!HUB_MODE) return;

    async function fetchFaults() {
      try {
        const data = (await hubRequest('/api/v1/faults')) as WireFaults;
        setFaults(data.items.map(fault => fault.message));
        setFaultsFailed(false);
      } catch {
        setFaultsFailed(true);
      }
    }

    fetchFaults();
    const interval = setInterval(fetchFaults, 10000);
    return () => clearInterval(interval);
  }, []);

  if (!HUB_MODE) {
    return (
      <div className="space-y-6">
        <DashboardHeader />
      </div>
    );
  }

  return (
    <div className="space-y-6">
      <DashboardHeader />
      <HubHealth status={healthStatus} />
      <Card>
        <CardHeader>
          <CardTitle className="flex items-center gap-2">
            {(faultsFailed || (faults?.length ?? 0) > 0) && (
              <AlertTriangle className="size-5 text-destructive" />
            )}
            Issues
          </CardTitle>
        </CardHeader>
        <CardContent>
          <FaultList faults={faults} failed={faultsFailed} />
        </CardContent>
      </Card>
    </div>
  );
}

function DashboardHeader() {
  return (
    <PageHeader
      title="Dashboard"
      description="Monitor your space, builds, and sensor readings."
    />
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
