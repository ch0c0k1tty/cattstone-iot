import {useEffect} from 'react';

/**
 * Calls `load` now and every `intervalMs` after, until the component unmounts
 * or `load` changes, which aborts the signal of every call still running.
 * Keep `load` stable with useCallback, or it restarts on every render.
 */
export function usePolling(
  load: (signal: AbortSignal) => Promise<void>,
  intervalMs: number,
) {
  useEffect(() => {
    const controller = new AbortController();
    const run = () => void load(controller.signal);
    // The first call waits a tick, so its state updates land after the effect.
    const first = window.setTimeout(run, 0);
    const interval = window.setInterval(run, intervalMs);
    return () => {
      controller.abort();
      window.clearTimeout(first);
      window.clearInterval(interval);
    };
  }, [load, intervalMs]);
}
