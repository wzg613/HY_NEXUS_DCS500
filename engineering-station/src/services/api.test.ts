import { afterEach, describe, expect, it, vi } from 'vitest';
import { ApiClient, ApiError } from './api';

afterEach(() => vi.unstubAllGlobals());

function mockJson(status: number, body: unknown) {
  vi.stubGlobal('fetch', vi.fn(async () => new Response(JSON.stringify(body), {
    status, headers: { 'Content-Type': 'application/json' },
  })));
}

describe('ApiClient', () => {
  it('login returns token', async () => {
    mockJson(200, { token: 't1', role: 'admin' });
    const c = new ApiClient();
    c.setBase('http://127.0.0.1:8085');
    await expect(c.login('admin', 'x')).resolves.toEqual({ token: 't1', role: 'admin' });
  });

  it('maps server errors to ApiError', async () => {
    mockJson(400, { error: { code: 'E_ST', message: 'line 3: bad' } });
    const c = new ApiClient();
    await expect(c.compile('x')).rejects.toMatchObject({ code: 'E_ST', message: 'line 3: bad' });
  });

  it('sends bearer token', async () => {
    const fetchMock = vi.fn(async (_url: string, init: RequestInit) => {
      expect((init.headers as Headers).get('Authorization')).toBe('Bearer abc');
      return new Response('{"data":{"programs":[],"active":"","previous":""},"etag":"\\"\\""}', { status: 200 });
    });
    vi.stubGlobal('fetch', fetchMock);
    const c = new ApiClient();
    c.setToken('abc');
    await c.programs();
    expect(fetchMock).toHaveBeenCalled();
  });

  it('exposes ApiError type', () => {
    expect(new ApiError('E', 'm')).toBeInstanceOf(Error);
  });
});
