import {useCallback, useState} from 'react';

import {hubRequest} from '@/features/hub/request.ts';
import {usePolling} from '@/lib/use-polling.ts';

interface WireFaults {
  items: Array<{message: string}>;
}

/** The hub's current fault messages, fetched every ten seconds. */
export function useFaults() {
  // null until the first answer, while the page shows that it is loading.
  const [faults, setFaults] = useState<string[] | null>(null);
  const [failed, setFailed] = useState(false);

  const load = useCallback(async (signal: AbortSignal) => {
    try {
      const data = (await hubRequest('/api/v1/faults', {signal})) as WireFaults;
      if (signal.aborted) return;
      setFaults(data.items.map(fault => fault.message));
      setFailed(false);
    } catch {
      if (!signal.aborted) setFailed(true);
    }
  }, []);

  usePolling(load, 10_000);
  return {faults, failed};
}
