/**
 * Where the dashboard keeps the hub token. It lives in this tab's session
 * storage, never in the URL.
 */
const KEY = 'mitty-hub-token';
const AUTH_LOST = 'mitty-hub-auth-lost';

/** True when the dashboard was built for a real hub (`vite --mode hub`). */
export const HUB_MODE = import.meta.env.VITE_DATA_SOURCE === 'hub';

export class HubAuthError extends Error {
  constructor() {
    super('Sign in to the hub to continue.');
    this.name = 'HubAuthError';
  }
}

export function getHubToken() {
  return sessionStorage.getItem(KEY);
}

export function setHubToken(token: string) {
  sessionStorage.setItem(KEY, token);
}

export function clearHubToken() {
  sessionStorage.removeItem(KEY);
}

/**
 * Called when the hub rejects the token, so the sign-in screen can come back.
 */
export function notifyHubAuthLost() {
  clearHubToken();
  window.dispatchEvent(new Event(AUTH_LOST));
}

export function onHubAuthLost(listener: () => void) {
  window.addEventListener(AUTH_LOST, listener);
  return () => window.removeEventListener(AUTH_LOST, listener);
}
