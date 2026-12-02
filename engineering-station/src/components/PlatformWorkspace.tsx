import { useEffect, useRef, useState } from 'react';
import StEditor from './StEditor';
import DeviceDialog from './DeviceDialog';
import DevicePointsDialog from './DevicePointsDialog';
import VersionsDialog from './VersionsDialog';
import AlarmDialog from './AlarmDialog';
import LibraryDialog from './LibraryDialog';
import SettingsDialog from './SettingsDialog';
import LicenseDialog from './LicenseDialog';
import UsersDialog from './UsersDialog';
import DiagnosticsDialog from './DiagnosticsDialog';
import { PlatformApi, PlatformDevice, PlatformDiag, PlatformPou, PlatformPouResult, PlatformProject, PlatformVariable } from '../services/platform';
import { api as ctrlApi, IoSnapshot } from '../services/api';

const api = new PlatformApi();

export default function PlatformWorkspace({ onBack }: { onBack: () => void }) {
  const [projects, setProjects] = useState<PlatformProject[]>([]);
  const [project, setProject] = useState<PlatformProject | null>(null);
  const [pous, setPous] = useState<PlatformPou[]>([]);
  const [variables, setVariables] = useState<PlatformVariable[]>([]);
  const [devices, setDevices] = useState<PlatformDevice[]>([]);
  const [deviceDraft, setDeviceDraft] = useState<PlatformDevice | null>(null);
  const [deviceOpen, setDeviceOpen] = useState(false);
  const [pointsDevice, setPointsDevice] = useState<PlatformDevice | null>(null);
  const [pointOpts, setPointOpts] = useState<{ value: string; label: string; bool: boolean }[]>([]);
  const [refs, setRefs] = useState<{ pouName: string; line: number; text: string }[]>([]);
  const [io, setIo] = useState<IoSnapshot | null>(null);
  const [online, setOnline] = useState<Record<string, { value: number; quality: string }>>({});
  const [alarms, setAlarms] = useState<{ variable: string; target: string; failures: number; error: string }[]>([]);
  const [versionsOpen, setVersionsOpen] = useState(false);
  const [alarmOpen, setAlarmOpen] = useState(false);
  const [libraryOpen, setLibraryOpen] = useState(false);
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [licenseOpen, setLicenseOpen] = useState(false);
  const [usersOpen, setUsersOpen] = useState(false);
  const [diagOpen, setDiagOpen] = useState(false);
  const [token, setToken] = useState(() => localStorage.getItem('platform.token') ?? '');
  const [username, setUsername] = useState('admin');
  const [password, setPassword] = useState('');
  const [role, setRole] = useState(() => localStorage.getItem('platform.role') ?? '');
  const [expiresAt, setExpiresAt] = useState(() => localStorage.getItem('platform.expires') ?? '');
  const [pou, setPou] = useState<PlatformPou | null>(null);
  const [diags, setDiags] = useState<PlatformDiag[]>([]);
  const [pkg, setPkg] = useState('');
  const [errorLine, setErrorLine] = useState<number | undefined>(undefined);
  const [msg, setMsg] = useState('');
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  const [downloaded, setDownloaded] = useState(false);
  const importRef = useRef<HTMLInputElement | null>(null);

  async function loadProjects() {
    try {
      const r = await api.listProjects();
      setProjects(r.projects ?? []);
      if (!project && r.projects.length) await selectProject(r.projects[0]);
    } catch (e) { setError((e as Error).message); }
  }

  useEffect(() => {
    if (token) api.setToken(token);
    api.onUnauthorized = () => {
      localStorage.removeItem('platform.token');
      localStorage.removeItem('platform.role');
      setToken(''); setRole('');
      setError('登录已过期，请重新登录');
    };
    loadProjects(); /* eslint-disable-next-line */
  }, []);

  useEffect(() => {
    if (!project) return;
    let stop = false;
    async function tick() {
      try {
        const [v, o, al] = await Promise.all([ctrlApi.io(), api.online(project!.id), api.alarms(project!.id)]);
        if (stop) return;
        setIo(v);
        const map: Record<string, { value: number; quality: string }> = {};
        for (const row of o.variables ?? []) map[row.name] = { value: row.value, quality: row.quality };
        setOnline(map);
        setAlarms(al.alarms ?? []);
      } catch { /* 静默 */ }
    }
    tick();
    const t = setInterval(tick, 1500);
    return () => { stop = true; clearInterval(t); };
  }, [project?.id]);

  async function selectProject(p: PlatformProject) {
    setProject(p); setPou(null); setDiags([]); setPkg(''); setVariables([]);
    try {
      const r = await api.listPous(p.id);
      setPous(r.pous ?? []);
      const d = await api.listDevices(p.id);
      setDevices(d.devices ?? []);
      const opts: { value: string; label: string; bool: boolean }[] = [];
      for (const dev of d.devices ?? []) {
        const pts = await api.listPoints(dev.id);
        for (const pt of pts.points ?? []) {
          opts.push({ value: `dev:${dev.id}:${pt.id}`, label: `${dev.name}.${pt.name}`, bool: pt.type === 'bool' });
        }
      }
      setPointOpts(opts);
      if (r.pous.length) await selectPou(r.pous[0]);
    } catch (e) { setError((e as Error).message); }
  }

  async function selectPou(p: PlatformPou) {
    setPou(p); setDiags([]); setPkg(''); setRefs([]);
    try {
      const r = await api.listVariables(p.id);
      setVariables(r.variables ?? []);
    } catch (e) { setError((e as Error).message); }
  }

  function patchVar(i: number, patch: Partial<PlatformVariable>) {
    setVariables((list) => list.map((v, j) => (j === i ? { ...v, ...patch } : v)));
  }

  function addVar() {
    setVariables((list) => [...list, {
      id: `new-${Date.now()}`, projectId: project?.id ?? '', pouId: pou?.id,
      name: `v${list.length}`, type: 'REAL', scope: 'VAR_INPUT', retain: false,
    }]);
  }

  function removeVar(i: number) {
    setVariables((list) => list.filter((_, j) => j !== i));
  }

  async function saveVariables() {
    if (!pou) return;
    setBusy(true); setError(''); setMsg('');
    try {
      const r = await api.updateVariables(pou.id, variables);
      setPou(r.pou); setVariables(r.variables ?? []);
      if (downloaded && project && pou) {
        const d = await api.download(project.id, pou.name);
        setPkg(d.package);
        setMsg(`变量表已保存并重新下发：${d.pou}`);
      } else {
        setMsg('变量表已保存');
      }
    } catch (e) { setError((e as Error).message); } finally { setBusy(false); }
  }

  async function showRefs(name: string) {
    if (!project || !name) return;
    try {
      const r = await api.references(project.id, name);
      setRefs(r.references ?? []);
    } catch (e) { setError((e as Error).message); }
  }

  async function newProject() {
    const name = window.prompt('项目名称', 'demo');
    if (!name) return;
    try {
      const p = await api.createProject(name);
      await loadProjects();
      await selectProject(p);
    } catch (e) { setError((e as Error).message); }
  }

  async function exportProject() {
    if (!project) return;
    try {
      const data = await api.exportProject(project.id);
      const a = document.createElement('a');
      a.href = URL.createObjectURL(new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' }));
      a.download = `${project.name}.nxexport.json`;
      a.click();
      URL.revokeObjectURL(a.href);
      setMsg('已导出项目');
    } catch (e) { setError((e as Error).message); }
  }

  async function importProject(file: File) {
    try {
      const data = JSON.parse(await file.text());
      const p = await api.importProject(data);
      await loadProjects();
      await selectProject(p);
      setMsg(`已导入项目 ${p.name}`);
    } catch (e) { setError((e as Error).message); }
  }

  function openAddDevice() {
    setDeviceDraft(null); setDeviceOpen(true);
  }

  function openEditDevice(d: PlatformDevice) {
    setDeviceDraft(d); setDeviceOpen(true);
  }

  async function saveDevice(data: Partial<PlatformDevice>) {
    if (!project) return;
    try {
      if (deviceDraft) {
        const d = await api.updateDevice(deviceDraft.id, data);
        setDevices((list) => list.map((x) => (x.id === d.id ? d : x)));
        setMsg(`已更新设备 ${d.name}`);
      } else {
        const d = await api.createDevice(project.id, data);
        setDevices((list) => [...list, d]);
        setMsg(`已添加设备 ${d.name}`);
      }
      setDeviceOpen(false);
    } catch (e) { setError((e as Error).message); }
  }

  async function removeDevice(d: PlatformDevice) {
    if (!window.confirm(`删除设备 ${d.name}？`)) return;
    try {
      await api.deleteDevice(d.id);
      setDevices((list) => list.filter((x) => x.id !== d.id));
    } catch (e) { setError((e as Error).message); }
  }

  async function newPou() {
    if (!project) return;
    const name = window.prompt('POU 名称', 'Main');
    if (!name) return;
    const kind = window.prompt('类型 PROGRAM / FUNCTION_BLOCK / FUNCTION', 'PROGRAM') || 'PROGRAM';
    try {
      await api.createPou(project.id, name, kind);
      await selectProject(project);
    } catch (e) { setError((e as Error).message); }
  }

  async function save() {
    if (!pou) return;
    setBusy(true);
    try {
      const saved = await api.updatePou(pou);
      setPou(saved);
      const vr = await api.listVariables(saved.id);
      setVariables(vr.variables ?? []);
      setMsg('已保存');
    } catch (e) { setError((e as Error).message); } finally { setBusy(false); }
  }

  async function compile() {
    if (!project) return;
    setBusy(true); setError(''); setMsg('');
    try {
      const r = await api.compile(project.id);
      const mine: PlatformPouResult | undefined = r.results.find((x) => x.name === pou?.name);
      setDiags(mine?.diagnostics ?? []);
      setPkg(mine?.package ?? '');
      setErrorLine(mine?.diagnostics?.find((d) => d.severity === 0)?.line);
      setMsg(r.ok ? `编译成功（${mine?.irCount ?? 0} 条 IR）` : '编译失败');
    } catch (e) { setError((e as Error).message); } finally { setBusy(false); }
  }

  async function downloadToController() {
    if (!project) return;
    setBusy(true); setError(''); setMsg('');
    try {
      const r = await api.download(project.id, pou?.name ?? '');
      setPkg(r.package); setDownloaded(true);
      setMsg(`已下载并激活：${r.pou}（${r.inputs} 入 / ${r.outputs} 出）`);
    } catch (e) { setError(`下载失败：${(e as Error).message}`); } finally { setBusy(false); }
  }

  function download() {
    if (!pkg) return;
    const bin = atob(pkg);
    const bytes = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([bytes]));
    a.download = `${pou?.name || 'program'}.nsc`;
    a.click();
    URL.revokeObjectURL(a.href);
  }

  async function loginPlatform() {
    try {
      const r = await api.login(username, password);
      api.setToken(r.token);
      localStorage.setItem('platform.token', r.token);
      localStorage.setItem('platform.role', r.role);
      localStorage.setItem('platform.expires', r.expiresAt);
      setToken(r.token); setRole(r.role); setExpiresAt(r.expiresAt);
      setMsg(`已登录（${r.role}）`);
      await loadProjects();
    } catch (e) { setError((e as Error).message); }
  }

  async function logoutPlatform() {
    try { await api.logout(); } catch { /* ignore */ }
    api.setToken('');
    localStorage.removeItem('platform.token');
    localStorage.removeItem('platform.role');
    localStorage.removeItem('platform.expires');
    setToken(''); setRole(''); setExpiresAt('');
    setMsg('已退出');
  }

  function bindingOptions(v: PlatformVariable) {
    const isBool = v.type.toUpperCase() === 'BOOL';
    const base = isBool
      ? Array.from({ length: 16 }, (_, k) => `DI${k}`).concat(Array.from({ length: 16 }, (_, k) => `DO${k}`))
      : Array.from({ length: 8 }, (_, k) => `AI${k}`).concat(Array.from({ length: 8 }, (_, k) => `AO${k}`));
    const opts: { value: string; label: string; bool: boolean }[] = base.map((x) => ({ value: x, label: x, bool: isBool }));
    for (const o of pointOpts) if (o.bool === isBool) opts.push(o);
    return opts;
  }

  return (
    <div className="shell">
      <header className="menubar">
        <div className="brand">Nexus DCS 平台工程（P0）</div>
        <button className="btn" onClick={onBack}>返回控制器工程站</button>
        <span className="spacer" />
        <span className="muted">{api.base}</span>
      </header>
      <div className="commandbar">
        <button className="btn" onClick={newProject}>新建项目</button>
        <button className="btn" onClick={newPou} disabled={!project}>新建 POU</button>
        <button className="btn" onClick={exportProject} disabled={!project}>导出</button>
        <button className="btn" onClick={() => setVersionsOpen(true)} disabled={!project}>版本</button>
        <button className="btn" onClick={() => setLibraryOpen(true)} disabled={!project}>库</button>
        <button className="btn" onClick={() => setSettingsOpen(true)}>设置</button>
        <button className="btn" onClick={() => setLicenseOpen(true)}>许可</button>
        <button className="btn" onClick={() => setDiagOpen(true)}>运行诊断</button>
        {role === 'admin' && <button className="btn" onClick={() => setUsersOpen(true)}>用户</button>}
        <button className="btn" onClick={() => importRef.current?.click()}>导入</button>
        <input ref={importRef} type="file" accept=".json,.nxexport.json" hidden
               onChange={(e) => { const f = e.target.files?.[0]; if (f) importProject(f); e.target.value = ''; }} />
        <span className="sep" />
        <button className="btn" onClick={save} disabled={!pou || busy}>保存</button>
        <button className="btn primary" onClick={compile} disabled={!project || busy}>编译项目</button>
        <button className="btn" onClick={download} disabled={!pkg}>下载 .nsc</button>
        <button className="btn primary" onClick={downloadToController} disabled={!pou || busy}>下载到控制器</button>
        <span className="spacer" />
        {token && <span className="muted">{role || '已登录'} {expiresAt ? `· ${expiresAt}` : ''}</span>}
        {token && <button className="btn" onClick={logoutPlatform}>退出</button>}
        {!token && (
          <>
            <input className="input" style={{ width: 70 }} placeholder="用户" value={username} onChange={(e) => setUsername(e.target.value)} />
            <input className="input" style={{ width: 80 }} type="password" placeholder="密码" value={password} onChange={(e) => setPassword(e.target.value)} />
            <button className="btn" onClick={loginPlatform}>登录</button>
          </>
        )}
        {alarms.length > 0 && <span style={{ color: '#e06c75', cursor: 'pointer' }} onClick={() => setAlarmOpen(true)}>报警 {alarms.length}（写控制器失败）</span>}
        {msg && <span className="muted">{msg}</span>}
        {error && <span style={{ color: '#e06c75' }}>{error}</span>}
      </div>
      <main className="main platform-main">
        <aside className="tree">
          <div className="pane-head">项目</div>
          <div className="tree-scroll">
            <ul className="list">
              {projects.map((p) => (
                <li key={p.id} className={project?.id === p.id ? 'selected' : ''} onClick={() => selectProject(p)}>
                  <span className="name">{p.name}</span>
                </li>
              ))}
            </ul>
            <div className="node group">设备 <span className="badge">{devices.length}</span></div>
            <ul className="list">
              {devices.map((d) => (
                <li key={d.id} onClick={() => openEditDevice(d)}>
                  <span className="name">{d.name}</span>
                  <span className="chip">{d.protocol}</span>
                  <button className="mini" title="点表" onClick={(e) => { e.stopPropagation(); setPointsDevice(d); }}>▤</button>
                  <button className="mini" onClick={(e) => { e.stopPropagation(); removeDevice(d); }}>×</button>
                </li>
              ))}
            </ul>
            <button className="btn" onClick={openAddDevice} disabled={!project}>+ 添加设备</button>
            <div className="node group">POUs</div>
            <ul className="list">
              {pous.map((p) => (
                <li key={p.id} className={pou?.id === p.id ? 'selected' : ''} onClick={() => selectPou(p)}>
                  <span className="name">{p.name}</span>
                  <span className="chip">{p.kind}</span>
                </li>
              ))}
            </ul>
          </div>
        </aside>
        <section className="editor-area">
          <div className="tabs">
            <span className="tab-meta">{pou ? `${pou.name} [${pou.kind}]` : '未选择 POU'}</span>
          </div>
          <div className="editor-body">
            {pou ? (
              <StEditor value={pou.body} errorLine={errorLine} onChange={(v) => setPou({ ...pou, body: v })} />
            ) : <div className="empty">选择或新建 POU</div>}
          </div>
          <div className="bottom">
            <div className="bottom-tabs"><button className="on">诊断</button></div>
            <div className="msglist">
              {diags.length === 0 && <div className="empty">无诊断</div>}
              {diags.map((d, i) => (
                <div key={i} className={`msg ${d.severity === 0 ? 'error' : 'warn'}`}
                     style={{ cursor: 'pointer' }} onClick={() => setErrorLine(d.line)}>
                  <span className="ts">{d.line}:{d.col}</span>
                  <span>{d.code}: {d.message}</span>
                </div>
              ))}
            </div>
          </div>
        </section>
        <aside className="inspector">
          <div className="pane-head">变量表</div>
          <div className="inspector-scroll">
            {variables.length === 0 && <div className="empty">无变量</div>}
            <button className="btn" onClick={addVar} style={{ marginBottom: 6 }}>+ 变量</button>
            <button className="btn" onClick={saveVariables} disabled={busy || !pou} style={{ marginBottom: 6 }}>保存变量表</button>
            {variables.length > 0 && (
              <table className="table">
                <thead><tr><th>名称</th><th>类型</th><th>作用域</th><th>绑定/来源</th><th>控制器目标</th><th>值</th><th>初值</th><th>注释</th><th>R</th><th></th></tr></thead>
                <tbody>
                  {variables.map((v, i) => (
                    <tr key={v.id}>
                      <td><input className="input" style={{ width: 70 }} value={v.name}
                                 onChange={(e) => patchVar(i, { name: e.target.value })}
                                 onBlur={() => showRefs(v.name)} /></td>
                      <td>
                        <select className="input" value={v.type} onChange={(e) => patchVar(i, { type: e.target.value })}>
                          {['BOOL', 'INT', 'DINT', 'REAL', 'LREAL', 'TIME', 'STRING'].map((t) => <option key={t}>{t}</option>)}
                        </select>
                      </td>
                      <td>
                        <select className="input" value={v.scope} onChange={(e) => patchVar(i, { scope: e.target.value })}>
                          {['VAR_INPUT', 'VAR_OUTPUT', 'VAR_IN_OUT', 'VAR'].map((t) => <option key={t}>{t}</option>)}
                        </select>
                      </td>
                      <td>
                        <select className="input" value={v.binding ?? ''}
                                onChange={(e) => patchVar(i, { binding: e.target.value })}>
                          <option value="">—</option>
                          {bindingOptions(v).map((o) => <option key={o.value} value={o.value}>{o.label}</option>)}
                        </select>
                      </td>
                      <td>
                        <select className="input" value={v.target ?? ''} disabled={v.scope !== 'VAR_INPUT'}
                                onChange={(e) => patchVar(i, { target: e.target.value })}>
                          <option value="">—</option>
                          {(v.type.toUpperCase() === 'BOOL'
                            ? Array.from({ length: 16 }, (_, k) => `DO${k}`)
                            : Array.from({ length: 8 }, (_, k) => `AO${k}`)
                          ).map((p) => <option key={p}>{p}</option>)}
                        </select>
                      </td>
                      <td>{online[v.name]?.quality === 'good' ? online[v.name].value.toFixed(3) : (online[v.name]?.quality ?? '-')}</td>
                      <td><input className="input" style={{ width: 50 }} value={v.init ?? ''}
                                 onChange={(e) => patchVar(i, { init: e.target.value })} /></td>
                      <td><input className="input" style={{ width: 70 }} value={v.comment ?? ''}
                                 onChange={(e) => patchVar(i, { comment: e.target.value })} /></td>
                      <td><input type="checkbox" checked={!!v.retain}
                                 onChange={(e) => patchVar(i, { retain: e.target.checked })} /></td>
                      <td><button className="mini" onClick={() => removeVar(i)}>×</button></td>
                    </tr>
                  ))}
                </tbody>
              </table>
            )}
            <h4>控制器在线值</h4>
            {!io && <div className="empty">未连接控制器</div>}
            {io && (
              <table className="table">
                <thead><tr><th>点</th><th>值</th></tr></thead>
                <tbody>
                  {Array.from({ length: 8 }, (_, i) => (
                    <tr key={`ao${i}`}><td>AO{i}</td><td>{io.ao?.[i]?.toFixed(3) ?? '-'}</td></tr>
                  ))}
                  {Array.from({ length: 8 }, (_, i) => (
                    <tr key={`ai${i}`}><td>AI{i}</td><td>{io.ai?.[i]?.toFixed(3) ?? '-'}</td></tr>
                  ))}
                </tbody>
              </table>
            )}
            {refs.length > 0 && (
              <>
                <h4>引用</h4>
                {refs.map((r, i) => (
                  <div key={i} className="msg" style={{ cursor: 'pointer' }} onClick={() => setErrorLine(r.line)}>
                    <span className="ts">{r.pouName}:{r.line}</span> {r.text}
                  </div>
                ))}
              </>
            )}
          </div>
        </aside>
      </main>
      {deviceOpen && (
        <DeviceDialog device={deviceDraft} onSave={saveDevice} onCancel={() => setDeviceOpen(false)} />
      )}
      {pointsDevice && (
        <DevicePointsDialog device={pointsDevice} onClose={() => setPointsDevice(null)} />
      )}
      {versionsOpen && project && (
        <VersionsDialog project={project} onClose={() => setVersionsOpen(false)}
                        onRestored={(p) => { setVersionsOpen(false); loadProjects(); selectProject(p); }} />
      )}
      {alarmOpen && project && (
        <AlarmDialog projectId={project.id} alarms={alarms} onClose={() => setAlarmOpen(false)} />
      )}
      {libraryOpen && project && (
        <LibraryDialog project={project} onClose={() => setLibraryOpen(false)} />
      )}
      {settingsOpen && <SettingsDialog onClose={() => setSettingsOpen(false)} />}
      {licenseOpen && <LicenseDialog onClose={() => setLicenseOpen(false)} />}
      {usersOpen && <UsersDialog onClose={() => setUsersOpen(false)} />}
      {diagOpen && <DiagnosticsDialog onClose={() => setDiagOpen(false)} />}
    </div>
  );
}
