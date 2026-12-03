export interface PlatformProject {
  id: string; name: string; schemaVersion: number; createdAt: string;
}
export interface PlatformPou {
  id: string; projectId: string; name: string; kind: string;
  language: string; interfaceJson: string; body: string; checksum: string;
}
export interface PlatformDiag {
  severity: number; line: number; col: number; code: string; message: string;
}
export interface PlatformPouResult {
  name: string; kind: string; language: string;
  diagnostics: PlatformDiag[]; irCount: number; package?: string; lines?: number[];
}

export class PlatformApi {
  token = '';
  onUnauthorized?: () => void;

  constructor(public base = 'http://127.0.0.1:8086') {}

  setToken(t: string) { this.token = t; }

  login(username: string, password: string) {
    return this.req<{ token: string; role: string; expiresAt: string }>('/login', {
      method: 'POST', body: JSON.stringify({ username, password }),
    });
  }

  logout() { return this.req<{ ok: boolean }>('/logout', { method: 'POST', body: '{}' }); }
  refresh() { return this.req<{ expiresAt: string }>('/refresh', { method: 'POST', body: '{}' }); }

  private async req<T>(path: string, init: RequestInit = {}): Promise<T> {
    const headers = new Headers(init.headers);
    if (init.body) headers.set('Content-Type', 'application/json');
    if (this.token) headers.set('Authorization', `Bearer ${this.token}`);
    const r = await fetch(`${this.base}/api/v1${path}`, { ...init, headers });
    const text = await r.text();
    const data = text ? JSON.parse(text) : null;
    if (!r.ok) {
      const msg = (data as { error?: { message?: string } })?.error?.message || text;
      throw new Error(msg);
    }
    return data as T;
  }

  listProjects() { return this.req<{ projects: PlatformProject[] }>('/projects'); }
  createProject(name: string) {
    return this.req<PlatformProject>('/projects', { method: 'POST', body: JSON.stringify({ name }) });
  }
  listPous(projectId: string) { return this.req<{ pous: PlatformPou[] }>(`/projects/${projectId}/pous`); }
  createPou(projectId: string, name: string, kind = 'PROGRAM', language = 'ST', instanceOf = '') {
    return this.req<PlatformPou>(`/projects/${projectId}/pous`, {
      method: 'POST', body: JSON.stringify({ name, kind, language, body: '', instanceOf }),
    });
  }
  deletePou(id: string) { return this.req<{ ok: boolean }>(`/pous/${id}`, { method: 'DELETE' }); }
  updatePou(p: PlatformPou) {
    return this.req<PlatformPou>(`/pous/${p.id}`, { method: 'PUT', body: JSON.stringify(p) });
  }
  listVariables(pouId: string) { return this.req<{ variables: PlatformVariable[] }>(`/pous/${pouId}/variables`); }
  updateVariables(pouId: string, variables: PlatformVariable[]) {
    return this.req<{ pou: PlatformPou; variables: PlatformVariable[] }>(`/pous/${pouId}/variables`, {
      method: 'PUT', body: JSON.stringify({ variables }),
    });
  }
  download(projectId: string, pouName: string) {
    return this.req<{ ok: boolean; pou: string; inputs: number; outputs: number; package: string }>(
      `/projects/${projectId}/download`, { method: 'POST', body: JSON.stringify({ pouName }) });
  }
  rollback(projectId: string) {
    return this.req<{ active: number; previous: number }>(`/projects/${projectId}/rollback`, { method: 'POST', body: '{}' });
  }
  downloadPreview(projectId: string, pouName: string) {
    return this.req<any>(`/projects/${projectId}/download?preview=1`, { method: 'POST', body: JSON.stringify({ pouName }) });
  }
  exportProject(projectId: string) {
    return this.req<unknown>(`/projects/${projectId}/export`);
  }
  importProject(data: unknown) {
    return this.req<PlatformProject>('/projects/import', { method: 'POST', body: JSON.stringify(data) });
  }
  listDevices(projectId: string) { return this.req<{ devices: PlatformDevice[] }>(`/projects/${projectId}/devices`); }
  createDevice(projectId: string, d: Partial<PlatformDevice>) {
    return this.req<PlatformDevice>(`/projects/${projectId}/devices`, { method: 'POST', body: JSON.stringify(d) });
  }
  updateDevice(id: string, d: Partial<PlatformDevice>) {
    return this.req<PlatformDevice>(`/devices/${id}`, { method: 'PUT', body: JSON.stringify(d) });
  }
  moduleTemplates() { return this.req<{ templates: Record<string, Record<string, string>> }>(`/module-templates`); }
  events(projectId: string) { return this.req<{ events: { id: string; ts: string; kind: string; severity: string; message: string }[] }>(`/projects/${projectId}/events`); }
  hardwareConfig(projectId: string) { return this.req<any>(`/projects/${projectId}/hardware-config`); }
  listModules(deviceId: string) { return this.req<{ modules: DeviceModule[] }>(`/devices/${deviceId}/modules`); }
  createModule(deviceId: string, m: Partial<DeviceModule>) {
    return this.req<DeviceModule>(`/devices/${deviceId}/modules`, { method: 'POST', body: JSON.stringify(m) });
  }
  updateModule(id: string, m: Partial<DeviceModule>) { return this.req<DeviceModule>(`/device-modules/${id}`, { method: 'PUT', body: JSON.stringify(m) }); }
  deleteModule(id: string) { return this.req<{ ok: boolean }>(`/device-modules/${id}`, { method: 'DELETE' }); }
  listPoints(deviceId: string) { return this.req<{ points: DevicePoint[] }>(`/devices/${deviceId}/points`); }
  updatePoint(id: string, p: Partial<DevicePoint>) { return this.req<DevicePoint>(`/device-points/${id}`, { method: 'PUT', body: JSON.stringify(p) }); }
  createPoint(deviceId: string, p: Partial<DevicePoint>) {
    return this.req<DevicePoint>(`/devices/${deviceId}/points`, { method: 'POST', body: JSON.stringify(p) });
  }
  deletePoint(id: string) { return this.req<{ ok: boolean }>(`/device-points/${id}`, { method: 'DELETE' }); }
  deviceValues(id: string) {
    return this.req<{ ts: string; points: { id: string; name: string; value: number; ok: boolean; forced?: boolean; error?: string }[] }>(
      `/devices/${id}/values`);
  }
  forcePoint(deviceId: string, pointId: string, value: number) {
    return this.req<{ ok: boolean }>(`/devices/${deviceId}/force`, { method: 'POST', body: JSON.stringify({ pointId, value }) });
  }
  unforcePoint(deviceId: string, pointId: string) {
    return this.req<{ ok: boolean }>(`/devices/${deviceId}/unforce`, { method: 'POST', body: JSON.stringify({ pointId }) });
  }
  deviceHistory(deviceId: string, pointId: string, minutes = 60) {
    return this.req<{ point: string; minutes: number; samples: { ts: string; value: number; quality: string }[] }>(
      `/devices/${deviceId}/history?pointId=${encodeURIComponent(pointId)}&minutes=${minutes}`);
  }
  writePoint(deviceId: string, pointId: string, value: number) {
    return this.req<{ ok: boolean; error?: string }>(`/devices/${deviceId}/write`, {
      method: 'POST', body: JSON.stringify({ pointId, value }),
    });
  }
  testDevice(id: string) { return this.req<{ ok: boolean; value?: number; error?: string; ms: number }>(`/devices/${id}/test`, { method: 'POST', body: '{}' }); }
  deleteDevice(id: string) { return this.req<{ ok: boolean }>(`/devices/${id}`, { method: 'DELETE' }); }
  saveVersion(projectId: string, name: string) {
    return this.req<{ id: string; name: string }>(`/projects/${projectId}/versions`, { method: 'POST', body: JSON.stringify({ name }) });
  }
  listVersions(projectId: string) {
    return this.req<{ versions: { id: string; name: string; createdAt: string }[] }>(`/projects/${projectId}/versions`);
  }
  restoreVersion(projectId: string, versionId: string) {
    return this.req<PlatformProject>(`/projects/${projectId}/versions/${versionId}/restore`, { method: 'POST', body: '{}' });
  }
  diffVersion(projectId: string, versionId: string) {
    return this.req<{ added: string[]; removed: string[]; changed: string[] }>(`/projects/${projectId}/versions/${versionId}/diff`);
  }
  listLibraries(projectId: string) {
    return this.req<{ libraries: { id: string; name: string; version: string; content: string; dependencies?: string[]; visibility?: string }[] }>(`/projects/${projectId}/libraries`);
  }
  createLibrary(projectId: string, l: { name: string; version: string; content?: string; dependencies?: string[]; visibility?: string }) {
    return this.req<{ id: string }>(`/projects/${projectId}/libraries`, { method: 'POST', body: JSON.stringify(l) });
  }
  deleteLibrary(id: string) { return this.req<{ ok: boolean }>(`/libraries/${id}`, { method: 'DELETE' }); }
  listUsers() { return this.req<{ users: { id: string; username: string; role: string }[] }>('/users'); }
  createUser(u: { username: string; password: string; role: string }) {
    return this.req<{ id: string }>('/users', { method: 'POST', body: JSON.stringify(u) });
  }
  deleteUser(id: string) { return this.req<{ ok: boolean }>(`/users/${id}`, { method: 'DELETE' }); }
  debugState() { return this.req<{ paused: boolean; scans: number; pc: number; breakpoints: number[] }>(`/ctrl/debug`); }
  setBreakpoint(pc: number, enabled = true) { return this.req<{ ok: boolean }>(`/ctrl/debug`, { method: 'POST', body: JSON.stringify({ action: 'break', pc, enabled }) }); }
  debugAction(action: 'pause' | 'resume' | 'step') {
    return this.req<{ ok: boolean }>(`/ctrl/debug`, { method: 'POST', body: JSON.stringify({ action }) });
  }
  controllerVars() {
    return this.req<{ active: number; vars: { name: string; type: number; scope: number; index: number; value: number; writable: boolean; forced: boolean }[] }>(`/ctrl/vars`);
  }
  setControllerVar(name: string, value: number | null, force = false, clear = false) {
    const body: any = { name };
    if (value !== null) body.value = value;
    if (force) body.force = true;
    if (clear) body.clear = true;
    return this.req<{ ok: boolean }>(`/ctrl/vars`, { method: 'POST', body: JSON.stringify(body) });
  }
  diagnostics() {
    return this.req<{ version: string; uptimeSec: number; devices: number; points: number; values: number; scanMs: number; lastScan: string; controller: string; modbus: string; license: string }>('/diagnostics');
  }
  getLicense() {
    return this.req<{ status: string; plan: string; machineId: string; customer?: string; features?: string[]; limits?: Record<string, number> }>('/license');
  }
  activateLicense(lic: unknown) {
    return this.req<{ status: string; customer?: string }>('/license/activate', { method: 'POST', body: JSON.stringify(lic) });
  }
  transferLicense() {
    return this.req<{ machineId: string; requestedAt: string }>('/license/transfer', { method: 'POST', body: '{}' });
  }
  getSettings() { return this.req<{ versionKeep: number; autoSnapshot: boolean; cleanupDays: number }>('/settings'); }
  putSettings(s: { versionKeep: number; autoSnapshot: boolean; cleanupDays: number }) {
    return this.req<{ versionKeep: number; autoSnapshot: boolean; cleanupDays: number }>('/settings', { method: 'PUT', body: JSON.stringify(s) });
  }
  alarmEvents(projectId: string) {
    return this.req<{ events: { id: string; variable: string; target: string; message: string; severity: string; createdAt: string; acked: boolean }[] }>(`/projects/${projectId}/alarm-events`);
  }
  ackAlarmEvent(id: string) { return this.req<{ ok: boolean }>(`/alarm-events/${id}/ack`, { method: 'POST', body: '{}' }); }
  alarms(projectId: string) {
    return this.req<{ alarms: { variable: string; target: string; failures: number; error: string }[] }>(`/projects/${projectId}/alarms`);
  }
  ioMap(projectId: string) { return this.req<{ entries: IOMapEntry[] }>(`/projects/${projectId}/io-map`); }
  taskStatus() {
    return this.req<{ tasks: { id: string; name: string; periodMs: number; priority: number; enabled: boolean; paused: boolean; fault: boolean; executions: number; overruns: number; nextDueMs: number }[] }>(`/ctrl/tasks`);
  }
  taskReset(taskId: string) { return this.req<{ ok: boolean }>(`/ctrl/tasks/${taskId}/reset`, { method: 'POST', body: '{}' }); }
  taskBreakpoint(taskId: string, pc: number, enabled: boolean) {
    return this.req<{ ok: boolean }>(`/ctrl/tasks/${taskId}/debug`, { method: 'POST', body: JSON.stringify({ action: 'break', pc, enabled }) });
  }
  taskDebugAction(taskId: string, action: 'pause' | 'resume' | 'step') {
    return this.req<{ ok: boolean }>(`/ctrl/tasks/${taskId}/debug`, { method: 'POST', body: JSON.stringify({ action }) });
  }
  downloadTask(projectId: string, taskId: string) {
    return this.req<{ ok: boolean; task: string; pou: string; inputs: number; outputs: number; lines?: number[] }>(`/projects/${projectId}/tasks/${taskId}/download`, { method: 'POST', body: '{}' });
  }
  listTasks(projectId: string) { return this.req<{ tasks: PlatformTask[] }>(`/projects/${projectId}/tasks`); }
  createTask(projectId: string, t: Partial<PlatformTask>) {
    return this.req<PlatformTask>(`/projects/${projectId}/tasks`, { method: 'POST', body: JSON.stringify(t) });
  }
  updateTask(t: PlatformTask) { return this.req<PlatformTask>(`/tasks/${t.id}`, { method: 'PUT', body: JSON.stringify(t) }); }
  deleteTask(id: string) { return this.req<{ ok: boolean }>(`/tasks/${id}`, { method: 'DELETE' }); }

  listTags(projectId: string) { return this.req<{ tags: PlatformTag[] }>(`/projects/${projectId}/tags`); }
  createTag(projectId: string, t: Partial<PlatformTag>) {
    return this.req<PlatformTag>(`/projects/${projectId}/tags`, { method: 'POST', body: JSON.stringify(t) });
  }
  updateTag(t: PlatformTag) { return this.req<PlatformTag>(`/tags/${t.id}`, { method: 'PUT', body: JSON.stringify(t) }); }
  deleteTag(id: string) { return this.req<{ ok: boolean }>(`/tags/${id}`, { method: 'DELETE' }); }
  online(projectId: string) {
    return this.req<{ ts: string; error?: string; variables: { name: string; type: string; scope: string; binding: string; value: number; ok: boolean; quality: string }[] }>(
      `/projects/${projectId}/online`);
  }
  search(projectId: string, q: string) {
    return this.req<{ query: string; hits: { kind: string; id?: string; name: string; type?: string; pouId?: string; pouName?: string; line?: number; text?: string }[] }>(
      `/projects/${projectId}/search?q=${encodeURIComponent(q)}`);
  }
  renameSymbol(projectId: string, kind: string, id: string, newName: string) {
    return this.req<{ ok: boolean; old: string; new: string }>(`/projects/${projectId}/rename`, {
      method: 'POST', body: JSON.stringify({ kind, id, newName }),
    });
  }
  references(projectId: string, name: string) {
    return this.req<{ references: { pouId: string; pouName: string; line: number; text: string }[] }>(
      `/projects/${projectId}/references?name=${encodeURIComponent(name)}`);
  }
  listSymbols(projectId: string) { return this.req<{ symbols: PlatformSymbol[] }>(`/projects/${projectId}/symbols`); }
  compile(projectId: string, force = false) {
    return this.req<{ ok: boolean; results: PlatformPouResult[] }>(`/projects/${projectId}/compile${force ? '?force=1' : ''}`, { method: 'POST', body: '{}' });
  }
}

export interface PlatformVariable {
  id: string; projectId: string; pouId?: string;
  name: string; type: string; scope: string;
  init?: string; retain: boolean; constant?: boolean; comment?: string; binding?: string; target?: string;
}

export interface PlatformSymbol {
  id: string; projectId: string; name: string;
  kind: string; type: string; ownerId: string; refCount: number;
}


export interface PlatformDevice {
  id: string; projectId: string; name: string;
  type: string; protocol: string; address: string; params: string;
  byteOrder?: string; wordOrder?: string;
}

export interface DevicePoint {
  id: string; deviceId: string; name: string;
  function: string; address: number; type: string;
  scale: number; unit: string; byteOrder?: string; wordOrder?: string; moduleId?: string;
}

export interface PlatformTask {
  id: string; projectId: string; name: string;
  kind: string; intervalMs: number; priority: number;
  programId?: string; enabled: boolean;
}

export interface PlatformTag {
  id: string; projectId: string; name: string; type: string;
  address?: string; binding?: string; comment?: string;
  readonly: boolean; retain: boolean;
}

export interface IOMapEntry {
  tagId: string; tagName: string; type: string;
  address?: string; binding?: string;
  deviceId?: string; deviceName?: string;
  pointId?: string; pointName?: string; pointType?: string;
  readonly: boolean;
}

export interface DeviceModule {
  id: string; deviceId: string; slot: number; name: string; type: string; params: string;
}
