import {useState, type FormEvent} from 'react';

import {Button} from '@/components/ui/button';
import {Card, CardContent, CardHeader, CardTitle} from '@/components/ui/card';
import {Input} from '@/components/ui/input';

import {setHubToken} from './token.ts';

/**
 * Asks for the hub token once per browser tab. The hub checks it on every
 * request.
 */
export function SignIn({onSignedIn}: {onSignedIn: () => void}) {
  const [token, setToken] = useState('');
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);

  async function submit(event: FormEvent) {
    event.preventDefault();
    const value = token.trim();
    if (!value) return;
    setBusy(true);
    setError(null);
    try {
      const res = await fetch('/api/v1/system', {
        headers: {Authorization: `Bearer ${value}`},
      });
      if (res.status === 401) {
        setError('The hub did not accept that token.');
      } else if (!res.ok) {
        setError('The hub returned an error. Try again.');
      } else {
        setHubToken(value);
        setToken('');
        onSignedIn();
      }
    } catch {
      setError('Could not reach the hub. Check that it is running.');
    } finally {
      setBusy(false);
    }
  }

  return (
    <section className="mx-auto max-w-md" aria-label="Connect to your hub">
      <Card>
        <CardHeader>
          <CardTitle className="text-xl">Connect to your hub</CardTitle>
        </CardHeader>
        <CardContent>
          <form className="space-y-4" onSubmit={event => void submit(event)}>
            <div className="space-y-2">
              <label htmlFor="hub-token" className="text-sm font-medium">
                Hub token
              </label>
              <Input
                id="hub-token"
                type="password"
                autoComplete="off"
                value={token}
                onChange={event => setToken(event.target.value)}
                aria-describedby={error ? 'hub-token-error' : undefined}
                aria-invalid={error ? true : undefined}
              />
              <p className="text-xs text-muted-foreground">
                This is the MITTY_TOKEN the hub was started with. It stays in
                this browser tab only.
              </p>
            </div>
            {error && (
              <p
                id="hub-token-error"
                role="alert"
                className="text-sm text-destructive"
              >
                {error}
              </p>
            )}
            <Button type="submit" disabled={busy || !token.trim()}>
              {busy ? 'Connecting…' : 'Connect'}
            </Button>
          </form>
        </CardContent>
      </Card>
    </section>
  );
}
