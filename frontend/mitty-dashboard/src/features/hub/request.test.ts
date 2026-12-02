import {afterEach, beforeEach, describe, expect, it, vi} from 'vitest';

import {stubBrowser, stubFetch} from '@/test/hub-stubs.ts';

import {HubError, hubRequest} from './request.ts';
import {getHubToken, HubAuthError, setHubToken} from './token.ts';

describe('hubRequest', () => {
  beforeEach(() => {
    stubBrowser();
    setHubToken('token-for-tests');
  });
  afterEach(() => vi.unstubAllGlobals());

  it('sends the token', async () => {
    const calls = stubFetch(() => ({status: 200, body: {}}));
    await hubRequest('/api/v1/space');
    const headers = new Headers(calls[0].init.headers);
    expect(headers.get('Authorization')).toBe('Bearer token-for-tests');
  });

  it("throws HubError with the hub's body", async () => {
    const body = {
      code: 'invalid_automation',
      message: 'No part "lamp".',
      ruleId: 'r1',
    };
    stubFetch(() => ({status: 422, body}));
    const error: unknown = await hubRequest('/api/v1/automations/a').catch(
      (e: unknown) => e,
    );
    expect(error).toBeInstanceOf(HubError);
    const hubError = error as HubError;
    expect(hubError.status).toBe(422);
    expect(hubError.message).toBe('No part "lamp".');
    expect(hubError.body).toEqual(body);
  });

  it('signs out on 401', async () => {
    stubFetch(() => ({status: 401, body: {}}));
    await expect(hubRequest('/api/v1/space')).rejects.toBeInstanceOf(
      HubAuthError,
    );
    expect(getHubToken()).toBeNull();
  });

  it('resolves an empty body to null', async () => {
    stubFetch(() => ({status: 204}));
    expect(await hubRequest('/api/v1/automations/a')).toBeNull();
  });
});
