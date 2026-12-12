import {vi} from 'vitest';

/**
 * Stands in for the browser's sessionStorage and window, which Vitest's node
 * environment lacks.
 */
export function stubBrowser() {
  const store = new Map<string, string>();
  vi.stubGlobal('sessionStorage', {
    getItem: (key: string) => store.get(key) ?? null,
    setItem: (key: string, value: string) => void store.set(key, value),
    removeItem: (key: string) => void store.delete(key),
  });
  vi.stubGlobal('window', new EventTarget());
}

/**
 * Replaces fetch with one answering each call from `answer`, and returns the
 * calls made.
 */
export function stubFetch(
  answer: (url: string, init: RequestInit) => {status: number; body?: unknown},
) {
  const calls: {url: string; init: RequestInit}[] = [];
  vi.stubGlobal('fetch', async (url: string, init: RequestInit) => {
    calls.push({url, init});
    const {status, body} = answer(url, init);
    const text = body === undefined ? null : JSON.stringify(body);
    return new Response(text, {status});
  });
  return calls;
}
