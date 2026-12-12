import {useCallback, useState} from 'react';

import {usePolling} from '@/lib/use-polling.ts';

/** 'unknown' until the first health check answers. */
export type HealthStatus = 'ok' | 'error' | 'unknown';

/** Asks the hub's /health endpoint how it is, every five seconds. */
export function useHubHealth(): HealthStatus {
  const [status, setStatus] = useState<HealthStatus>('unknown');

  const check = useCallback(async (signal: AbortSignal) => {
    let next: HealthStatus = 'error';
    try {
      const response = await fetch('/health', {signal});
      if (response.ok) {
        const data = (await response.json()) as {status: string};
        if (data.status === 'ok') next = 'ok';
      }
    } catch {
      // Unreachable counts as down.
    }
    if (!signal.aborted) setStatus(next);
  }, []);

  usePolling(check, 5_000);
  return status;
}
