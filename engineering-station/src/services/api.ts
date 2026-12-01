export interface Program {
  id: string; name: string; state: string;
  inputCount: number; outputCount: number; localCount: number; instrCount: number;
  size: number; checksum: string; controllerId?: string;
  createdAt: string; activatedAt?: string; createdBy?: string; note?: string;
  bindings?: { inputs: string[]; outputs: string[] };
}
export interface ProgramList { programs: Program[]; active: string; previous: string; }
export interface IoSnapshot { di: boolean[]; do: boolean[]; ai: number[]; ao: number[]; ts: string; }
export interface Reconcile {
  inSync: boolean;
  local: { id: string; controllerId: string };
  controller: { active: string; previous: string };
}
export interface CompileResult {
  ok: boolean; instructions: number; inputs: number; outputs: number; locals: number; package: string;
}

export class ApiError extends Error {
  code: string;
  constructor(code: string, message: string) { super(message); this.code = code; }
}

export class ApiClient {
  private base = 'http://127.0.0.1:8085';
  private token = '';

  setBase(base: string) { this.base = base.replace(/\/+$/, ''); }
  getBase() { return this.base; }
  setToken(token: string) { this.token = token; }

  private async request<T>(path: string, init: RequestInit = {}): Promise<T> {
    const headers = new Headers(init.headers);
    if (this.token) headers.set('Authorization', `Bearer ${this.token}`);
    if (init.body && !(init.body instanceof FormData)) headers.set('Content-Type', 'application/json');
    const resp = await fetch(`${this.base}/api/v1${path}`, { ...init, headers });
    const text = await resp.text();
    let data: unknown = null;
    try { data = text ? JSON.parse(text) : null; } catch { /* non-json */ }
    if (!resp.ok) {
      const err = data as { error?: { code?: string; message?: string } } | null;
      throw new ApiError(err?.error?.code || `HTTP_${resp.status}`, err?.error?.message || text || '请求失败');
    }
    return data as T;
  }

  async login(username: string, password: string): Promise<{ token: string; role: string }> {
    return this.request('/auth/login', { method: 'POST', body: JSON.stringify({ username, password }) });
  }

  async programs(): Promise<ProgramList> {
    const r = await this.request<{ data: ProgramList }>('/ctrl/programs');
    return (r.data ?? (r as unknown as ProgramList));
  }
  program(id: string) { return this.request<Program>(`/ctrl/programs/${encodeURIComponent(id)}`); }
  activate(id: string) { return this.request<{ active: string; previous: string }>('/ctrl/programs/activate', { method: 'POST', body: JSON.stringify({ id }) }); }
  rollback() { return this.request<{ active: string; previous: string }>('/ctrl/programs/rollback', { method: 'POST', body: '{}' }); }
  remove(id: string) { return this.request<void>(`/ctrl/programs/${encodeURIComponent(id)}`, { method: 'DELETE' }); }
  compile(source: string) { return this.request<CompileResult>('/ctrl/compile', { method: 'POST', body: JSON.stringify({ source }) }); }
  compileFbd(fbd: unknown) { return this.request<{ st: string; warnings: string[] }>('/ctrl/fbd/compile', { method: 'POST', body: JSON.stringify(fbd) }); }
  setBindings(id: string, inputs: string[], outputs: string[]) {
    return this.request<Program>(`/ctrl/programs/${encodeURIComponent(id)}/bindings`, {
      method: 'PUT', body: JSON.stringify({ inputs, outputs }),
    });
  }
  io() { return this.request<IoSnapshot>('/ctrl/io'); }
  reconcile() { return this.request<Reconcile>('/ctrl/reconcile'); }

  async upload(file: File, name: string, note: string): Promise<Program> {
    const fd = new FormData();
    fd.append('package', file, file.name);
    if (name.trim()) fd.append('name', name.trim());
    if (note.trim()) fd.append('note', note.trim());
    return this.request<Program>('/ctrl/programs', { method: 'POST', body: fd });
  }
}

export const api = new ApiClient();
