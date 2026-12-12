import {getHubToken, HubAuthError, notifyHubAuthLost} from './token.ts';

/**
 * A hub answer other than 2xx or 401: its status, parsed body, and the hub's
 * message.
 */
export class HubError extends Error {
  readonly status: number;
  readonly body: unknown;

  constructor(status: number, body: unknown, message: string) {
    super(message);
    this.name = 'HubError';
    this.status = status;
    this.body = body;
  }
}

function parse(text: string): unknown {
  try {
    return text ? JSON.parse(text) : null;
  } catch {
    return null;
  }
}

function messageOf(body: unknown, status: number) {
  const message = (body as {message?: unknown} | null)?.message;
  return typeof message === 'string'
    ? message
    : `The hub returned an error (${status}).`;
}

/**
 * Sends a request with the hub token. Throws HubAuthError on a missing token
 * or 401, which also brings back the sign-in screen, and HubError otherwise.
 */
export async function hubRequest(
  path: string,
  init?: RequestInit,
  baseUrl = '',
): Promise<unknown> {
  const token = getHubToken();
  if (!token) {
    notifyHubAuthLost();
    throw new HubAuthError();
  }
  const headers = new Headers(init?.headers);
  headers.set('Authorization', `Bearer ${token}`);
  const response = await fetch(`${baseUrl}${path}`, {...init, headers});
  if (response.status === 401) {
    notifyHubAuthLost();
    throw new HubAuthError();
  }
  const body = parse(await response.text());
  if (!response.ok) {
    throw new HubError(response.status, body, messageOf(body, response.status));
  }
  return body;
}
