import {useEffect, useState} from 'react';
import {Card, CardContent, CardHeader, CardTitle} from '@/components/ui/card';
import {Render} from '@/components/Render.tsx';
import {hubRequest} from '@/features/hub/request';
import {HUB_MODE} from '@/features/hub/token';
import {AlertTriangle} from 'lucide-react';

type HealthStatus = 'ok' | 'error' | 'unknown';

interface WireFaults {
  items: Array<{message: string}>;
}

export function DashboardPage() {
  const [healthStatus, setHealthStatus] = useState<HealthStatus>('unknown');
  const [loading, setLoading] = useState(true);
  // null until the first response, so a refresh keeps the current list on screen.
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
      } finally {
        setLoading(false);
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

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-3xl font-semibold tracking-tight">Dashboard</h1>
        <p className="text-muted-foreground">
          Monitor your space, builds, and sensor readings.
        </p>
      </div>

      <div className="grid gap-6">
        {/* Hub Status Indicator */}
        {HUB_MODE && (
          <div
            className={`flex items-center gap-3 rounded-lg border px-4 py-3 ${
              healthStatus === 'ok'
                ? 'bg-primary text-primary-foreground'
                : healthStatus === 'error'
                  ? 'border-destructive/20 bg-destructive/10 text-destructive'
                  : 'bg-muted text-muted-foreground'
            }`}
          >
            <div className="render-lg">
              <Render name={healthStatus === 'ok' ? 'hub-on' : 'hub-off'} />
            </div>
            <div>
              <div className="text-sm font-medium">
                {loading
                  ? 'Checking...'
                  : healthStatus === 'ok'
                    ? 'Hub is online'
                    : healthStatus === 'error'
                      ? 'Hub is offline'
                      : 'Status unknown'}
              </div>
              <div className="text-xs opacity-75">
                {healthStatus === 'ok'
                  ? 'Connected and healthy'
                  : healthStatus === 'error'
                    ? 'Cannot reach hub'
                    : 'Initializing...'}
              </div>
            </div>
          </div>
        )}

        {/* Issues Card */}
        {HUB_MODE && (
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
              {faultsFailed ? (
                <p className="text-sm text-destructive">
                  Could not load issues from the hub.
                </p>
              ) : faults === null ? (
                <p className="text-sm text-muted-foreground">Loading...</p>
              ) : faults.length === 0 ? (
                <p className="text-sm text-muted-foreground">
                  No issues found 🎉
                </p>
              ) : (
                <ul className="space-y-2">
                  {faults.map((fault, index) => (
                    <li key={index} className="flex gap-2 text-sm">
                      <span className="text-destructive">•</span>
                      <span>{fault}</span>
                    </li>
                  ))}
                </ul>
              )}
            </CardContent>
          </Card>
        )}
      </div>
    </div>
  );
}
