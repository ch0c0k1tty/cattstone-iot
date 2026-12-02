import {HubError, hubRequest} from '@/features/hub/request.ts';
import {HubAuthError} from '@/features/hub/token.ts';

import type {Automation, RuleDocument} from './format.ts';
import {partsFromHub, setParts, type HubPart} from './phrasebook.ts';
import type {RuleStorage} from './storage.ts';

/** What went wrong with a write: in one rule, or with the automation as a whole. */
export interface Problem {
  ruleId: string | null;
  message: string;
}

const path = (id: string) => `/api/v1/automations/${encodeURIComponent(id)}`;

function send(automation: Automation, headers: Record<string, string> = {}) {
  return hubRequest(path(automation.id), {
    method: 'PUT',
    headers: {'Content-Type': 'application/json', ...headers},
    body: JSON.stringify(automation),
  }).then(() => undefined);
}

/**
 * The hub build's storage. Loading also takes the editor's parts from the
 * hub, so the editor can render once load() resolves.
 */
export const hubRules: RuleStorage = {
  initial: () => null,
  async load() {
    const [doc, parts] = await Promise.all([
      hubRequest('/api/v1/automations'),
      hubRequest('/api/v1/parts'),
    ]);
    setParts(partsFromHub((parts as {items: HubPart[]}).items));
    return doc as RuleDocument;
  },
  put: automation => send(automation),
  create: automation => send(automation, {'If-None-Match': '*'}),
  remove: id => hubRequest(path(id), {method: 'DELETE'}).then(() => undefined),
};

/** What to show for a failed write. Null for a lost sign-in, which brings back the sign-in screen instead. */
export function problemFrom(error: unknown): Problem | null {
  if (error instanceof HubAuthError) return null;
  if (error instanceof HubError && error.status === 412) {
    return {
      ruleId: null,
      message:
        'Another device just added an automation with this name. Try again.',
    };
  }
  if (error instanceof HubError) {
    const ruleId = (error.body as {ruleId?: unknown} | null)?.ruleId;
    return {
      ruleId: typeof ruleId === 'string' ? ruleId : null,
      message: error.message,
    };
  }
  const message =
    error instanceof Error ? error.message : 'Something went wrong.';
  return {ruleId: null, message};
}
