import { useEffect, useRef, useState } from 'react';
import StEditor from './StEditor';
import FbdEditor from './FbdEditor';
import { FbdDoc, blankFbd } from '../model/project';
import DeviceDialog from './DeviceDialog';
import DevicePointsDialog from './DevicePointsDialog';
import VersionsDialog from './VersionsDialog';
import AlarmDialog from './AlarmDialog';
import LibraryDialog from './LibraryDialog';
import SettingsDialog from './SettingsDialog';
import LicenseDialog from './LicenseDialog';
import UsersDialog from './UsersDialog';
import DiagnosticsDialog from './DiagnosticsDialog';
import TasksDialog from './TasksDialog';
import TagsDialog from './TagsDialog';
import IOMapDialog from './IOMapDialog';
import SearchDialog from './SearchDialog';
import HardwareDialog from './HardwareDialog';
import { PlatformApi, PlatformDevice, PlatformDiag, PlatformPou, PlatformPouResult, PlatformProject, PlatformTag, PlatformTask, PlatformVariable } from '../services/platform';
import { api as ctrlApi, IoSnapshot } from '../services/api';
import { joinPouBody, splitPouBody } from '../model/stBody';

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
  const [refs, setRefs] = useState<{ pouId: string; pouName: string; line: number; text: string }[]>([]);
  const [refSymbol, setRefSymbol] = useState('');
  const [watch, setWatch] = useState<string[]>(() => { try { return JSON.parse(localStorage.getItem('wb.watch') ?? '[]'); } catch { return []; } });
  const [watchAdd, setWatchAdd] = useState('');
  const [watchVals, setWatchVals] = useState<Record<string, string>>({});
  const [ctrlVars, setCtrlVars] = useState<Record<string, { value: number; forced: boolean }>>({});
  const [ctrlVarsOk, setCtrlVarsOk] = useState(true);
  const [debug, setDebug] = useState<{ paused: boolean; scans: number; pc: number; breakpoints: number[] }>({ paused: false, scans: 0, pc: 0, breakpoints: [] });
  const [preview, setPreview] = useState<any>(null);
  const [lineMap, setLineMap] = useState<number[]>([]);
  const [msgIndex, setMsgIndex] = useState(0);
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
  const [openPous, setOpenPous] = useState<PlatformPou[]>([]);
  const [dirtyIds, setDirtyIds] = useState<string[]>([]);
  const dirty = !!pou && dirtyIds.includes(pou.id);
  const [messages, setMessages] = useState<{ pou: string; line: number; col: number; code: string; message: string; severity: number }[]>([]);
  const [bottomTab, setBottomTab] = useState<'messages' | 'diagnostics' | 'online' | 'references' | 'watch'>('messages');
  const [inspectorTab, setInspectorTab] = useState<'properties' | 'toolbox'>('toolbox');
  const [declH, setDeclH] = useState(() => Number(localStorage.getItem('wb.declH') ?? 220));
  const [declCollapsed, setDeclCollapsed] = useState(() => localStorage.getItem('wb.declCollapsed') === '1');
  const [toolboxQuery, setToolboxQuery] = useState('');
  const [expandedProjects, setExpandedProjects] = useState<string[]>([]);
  const [collapsedGroups, setCollapsedGroups] = useState<string[]>([]);
  const [expandedDevices, setExpandedDevices] = useState<string[]>([]);
  const [closedGroups, setClosedGroups] = useState<string[]>([]);
  const fbdApi = useRef<{ addBlock: (type: string) => void; addVar: (dir: 'input' | 'output') => void; addNote: () => void } | null>(null);
  const editorApi = useRef<{ insert: (text: string) => void } | null>(null);
  const [leftW, setLeftW] = useState(() => Number(localStorage.getItem('wb.left') ?? 280));
  const [rightW, setRightW] = useState(() => Number(localStorage.getItem('wb.right') ?? 360));
  const [collapsed, setCollapsed] = useState<{ left: boolean; right: boolean; bottom: boolean }>(() => {
    try { return JSON.parse(localStorage.getItem('wb.collapsed') ?? '{"left":false,"right":false,"bottom":false}'); }
    catch { return { left: false, right: false, bottom: false }; }
  });
  const [ctx, setCtx] = useState<{ x: number; y: number; kind: 'project' | 'device' | 'pou'; id: string } | null>(null);
  const [loginOpen, setLoginOpen] = useState(false);
  const [editorView, setEditorView] = useState<'impl' | 'decl'>('impl');
  const [tasks, setTasks] = useState<PlatformTask[]>([]);
  const [tags, setTags] = useState<PlatformTag[]>([]);
  const [selIec, setSelIec] = useState<{ kind: 'task' | 'tag'; id: string } | null>(null);
  const [tasksOpen, setTasksOpen] = useState(false);
  const [tagsOpen, setTagsOpen] = useState(false);
  const [ioMapOpen, setIoMapOpen] = useState(false);
  const [searchOpen, setSearchOpen] = useState(false);
  const [hardwareDevice, setHardwareDevice] = useState<PlatformDevice | null>(null);
  const importRef = useRef<HTMLInputElement | null>(null);

  async function loadProjects() {
    try {
      const r = await api.listProjects();
      setProjects(r.projects ?? []);
      if (!project && r.projects.length) await selectProject(r.projects[0]);
    } catch (e) { setError((e as Error).message); }
  }

  useEffect(() => {
    localStorage.setItem('wb.watch', JSON.stringify(watch));
  }, [watch]);

  useEffect(() => {
    localStorage.setItem('wb.left', String(leftW));
    localStorage.setItem('wb.declH', String(declH));
    localStorage.setItem('wb.declCollapsed', declCollapsed ? '1' : '0');
    localStorage.setItem('wb.right', String(rightW));
    localStorage.setItem('wb.collapsed', JSON.stringify(collapsed));
  }, [leftW, rightW, collapsed, declH, declCollapsed]);

  useEffect(() => {
    const close = () => setCtx(null);
    window.addEventListener('click', close);
    return () => window.removeEventListener('click', close);
  }, []);

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
        e.preventDefault();
        if (pou) void save();
      }
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
    /* eslint-disable-next-line */
  }, [pou, variables]);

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
        const cvp = api.controllerVars().then((r) => { setCtrlVarsOk(true); return r; }).catch(() => { setCtrlVarsOk(false); return { vars: [] as { name: string; value: number; forced: boolean }[] }; });
        api.debugState().then(setDebug).catch(() => undefined);
        const [v, o, al, cv] = await Promise.all([ctrlApi.io(), api.online(project!.id), api.alarms(project!.id), cvp]);
        if (stop) return;
        setIo(v);
        const map: Record<string, { value: number; quality: string }> = {};
        for (const row of o.variables ?? []) map[row.name] = { value: row.value, quality: row.quality };
        const cm: Record<string, { value: number; forced: boolean }> = {};
        for (const row of cv.vars ?? []) cm[row.name] = { value: row.value, forced: row.forced };
        setCtrlVars(cm);
        const merged = { ...map };
        for (const [k, v] of Object.entries(cm)) merged[k] = { value: v.value, quality: 'good' };
        setOnline(merged);
        setAlarms(al.alarms ?? []);
      } catch { /* 静默 */ }
    }
    tick();
    const t = setInterval(tick, 1500);
    return () => { stop = true; clearInterval(t); };
  }, [project?.id]);

  async function selectProject(p: PlatformProject) {
    setProject(p); setPou(null); setDiags([]); setPkg(''); setVariables([]); setOpenPous([]); setMessages([]); setDirtyIds([]);
    setExpandedProjects((list) => (list.includes(p.id) ? list : [...list, p.id]));
    try {
      const r = await api.listPous(p.id);
      setPous(r.pous ?? []);
      const d = await api.listDevices(p.id);
      setDevices(d.devices ?? []);
      setTasks((await api.listTasks(p.id)).tasks ?? []);
      setTags((await api.listTags(p.id)).tags ?? []);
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
    if (p.language === 'FBD' && !p.body.trim()) {
      p = { ...p, body: JSON.stringify(blankFbd(p.name), null, 2) };
    }
    setPou(p); setDiags([]); setPkg(''); setRefs([]);
    setOpenPous((list) => (list.some((x) => x.id === p.id) ? list : [...list, p]));
    try {
      const r = await api.listVariables(p.id);
      setVariables(r.variables ?? []);
    } catch (e) { setError((e as Error).message); }
  }

  function markDirty() {
    if (pou) setDirtyIds((list) => (list.includes(pou.id) ? list : [...list, pou.id]));
  }

  function patchVar(i: number, patch: Partial<PlatformVariable>) {
    markDirty();
    setVariables((list) => list.map((v, j) => (j === i ? { ...v, ...patch } : v)));
  }

  function addVar() {
    markDirty();
    setVariables((list) => [...list, {
      id: `new-${Date.now()}`, projectId: project?.id ?? '', pouId: pou?.id,
      name: `v${list.length}`, type: 'REAL', scope: 'VAR_INPUT', retain: false,
    }]);
  }

  function removeVar(i: number) {
    markDirty();
    setVariables((list) => list.filter((_, j) => j !== i));
  }

  function closeTab(p: PlatformPou) {
    setOpenPous((list) => {
      const next = list.filter((x) => x.id !== p.id);
      if (pou?.id === p.id) {
        const last = next[next.length - 1] ?? null;
        setPou(last);
        if (last) { void selectPou(last); } else { setVariables([]); }
      }
      return next;
    });
  }

  function startResizeDecl(ev: { clientY: number; preventDefault: () => void }) {
    ev.preventDefault();
    const startY = ev.clientY;
    const startH = declH;
    const move = (e: PointerEvent) => setDeclH(Math.min(540, Math.max(80, startH + e.clientY - startY)));
    const up = () => { window.removeEventListener('pointermove', move); window.removeEventListener('pointerup', up); };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', up);
  }

  function startResize(side: 'left' | 'right', ev: { clientX: number; preventDefault: () => void }) {
    ev.preventDefault();
    const startX = ev.clientX;
    const startW = side === 'left' ? leftW : rightW;
    const move = (e: PointerEvent) => {
      const d = e.clientX - startX;
      if (side === 'left') setLeftW(Math.min(420, Math.max(200, startW + d)));
      else setRightW(Math.min(620, Math.max(300, startW - d)));
    };
    const up = () => {
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', up);
    };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', up);
  }

  async function openMessage(m: { pou: string; line: number }) {
    if (!project) return;
    const target = pous.find((x) => x.name === m.pou);
    if (target && target.id !== pou?.id) await selectPou(target);
    setErrorLine(m.line);
    setBottomTab('diagnostics');
  }

  async function saveVariables() {
    if (!pou) return;
    setBusy(true); setError(''); setMsg('');
    try {
      const r = await api.updateVariables(pou.id, variables);
      setPou(r.pou); setVariables(r.variables ?? []); setDirtyIds((list) => list.filter((x) => x !== pou.id));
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
      setRefSymbol(name);
      setBottomTab('references');
    } catch (e) { setError((e as Error).message); }
  }

  async function openRef(r: { pouId: string; pouName: string; line: number }) {
    const target = pous.find((p) => p.id === r.pouId || p.name === r.pouName);
    if (target && target.id !== pou?.id) await selectPou(target);
    setErrorLine(r.line);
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

  async function renamePou(p: PlatformPou) {
    const name = window.prompt('POU 名称', p.name);
    if (!name || name === p.name) return;
    try {
      const saved = await api.updatePou({ ...p, name });
      setPous((list) => list.map((x) => (x.id === saved.id ? saved : x)));
      setOpenPous((list) => list.map((x) => (x.id === saved.id ? saved : x)));
      if (pou?.id === saved.id) setPou(saved);
      setMsg(`已重命名为 ${saved.name}`);
    } catch (e) { setError((e as Error).message); }
  }

  async function deletePouById(p: PlatformPou) {
    if (!window.confirm(`删除 POU ${p.name}？`)) return;
    try {
      await api.deletePou(p.id);
      setPous((list) => list.filter((x) => x.id !== p.id));
      setOpenPous((list) => list.filter((x) => x.id !== p.id));
      if (pou?.id === p.id) setPou(null);
      setMsg(`已删除 ${p.name}`);
    } catch (e) { setError((e as Error).message); }
  }

  async function newPou() {
    if (!project) return;
    const name = window.prompt('POU 名称', 'Main');
    if (!name) return;
    const kind = window.prompt('类型 PROGRAM / FUNCTION_BLOCK / FUNCTION / INSTANCE_DB', 'PROGRAM') || 'PROGRAM';
    const language = (window.prompt('语言 ST / FBD', 'ST') || 'ST').toUpperCase() === 'FBD' ? 'FBD' : 'ST';
    let instanceOf = '';
    if (kind === 'INSTANCE_DB') {
      const fbs = pous.filter((x) => x.kind === 'FUNCTION_BLOCK');
      if (fbs.length === 0) { setError('没有可用的 FUNCTION_BLOCK'); return; }
      const pick = window.prompt(`选择功能块：\n${fbs.map((x, i) => `${i + 1}. ${x.name}`).join('\n')}`, '1') || '1';
      instanceOf = (fbs[Number(pick) - 1] ?? fbs[0]).id;
    }
    try {
      await api.createPou(project.id, name, kind, language, instanceOf);
      await selectProject(project);
    } catch (e) { setError((e as Error).message); }
  }

  async function save() {
    if (!pou) return;
    setBusy(true);
    try {
      const saved = await api.updatePou(pou);
      setPou(saved); setDirtyIds((list) => list.filter((x) => x !== saved.id));
      const vr = await api.listVariables(saved.id);
      setVariables(vr.variables ?? []);
      setMsg('已保存');
    } catch (e) { setError((e as Error).message); } finally { setBusy(false); }
  }

  async function compile(force = false) {
    if (!project) return;
    setBusy(true); setError(''); setMsg('');
    try {
      const r = await api.compile(project.id, force);
      const mine: PlatformPouResult | undefined = r.results.find((x) => x.name === pou?.name);
      setDiags(mine?.diagnostics ?? []);
      const all: { pou: string; line: number; col: number; code: string; message: string; severity: number }[] = [];
      for (const res of r.results) for (const d of res.diagnostics) all.push({ pou: res.name, line: d.line, col: d.col, code: d.code, message: d.message, severity: d.severity });
      setMessages(all); setBottomTab('messages');
      setPkg(mine?.package ?? '');
      setLineMap(mine?.lines ?? []);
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

  async function rollback() {
    if (!project) return;
    try { const r = await api.rollback(project.id); setMsg(`已回滚：active=${r.active}`); }
    catch (e) { setError(`回滚失败：${(e as Error).message}`); }
  }

  async function compareDownload() {
    if (!project) return;
    try { setPreview(await api.downloadPreview(project.id, pou?.name ?? '')); }
    catch (e) { setError(`比较失败：${(e as Error).message}`); }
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
      setToken(r.token); setRole(r.role); setExpiresAt(r.expiresAt); setLoginOpen(false);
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

  function renderVariables() {
    return (
      <div className="var-pane">
        <div className="pane-actions">
          <button className="btn" onClick={addVar}>+ 变量</button>
          <button className="btn primary" onClick={saveVariables} disabled={busy || !pou}>保存变量表</button>
          {dirtyIds.length > 0 && <span className="dirty-hint">未保存</span>}
        </div>
        {variables.length === 0 && <div className="empty">无变量</div>}
        <datalist id="st-types">
          {['BOOL', 'INT', 'DINT', 'REAL', 'LREAL', 'TIME', 'STRING', 'ARRAY[0..9] OF REAL', 'ARRAY[0..15] OF BOOL'].map((t) => <option key={t} value={t} />)}
        </datalist>
        <div className="table-scroll">
          <table className="table var-table">
            <thead><tr><th>类别</th><th>名称</th><th>地址/绑定</th><th>数据类型</th><th>初值</th><th>保持</th><th>常量</th><th>特性</th><th>注释</th><th>目标</th><th>值</th><th /></tr></thead>
            <tbody>
              {variables.map((v, i) => (
                <tr key={v.id}>
                  <td>
                    <select className="input" value={v.scope} onChange={(e) => patchVar(i, { scope: e.target.value })}>
                      <option value="VAR_INPUT">IN</option>
                      <option value="VAR_OUTPUT">OUT</option>
                      <option value="VAR_IN_OUT">IN/OUT</option>
                      <option value="VAR">VAR</option>
                    </select>
                  </td>
                  <td><div style={{ display: 'flex', gap: 2 }}><input className="input" value={v.name}
                             onChange={(e) => patchVar(i, { name: e.target.value })}
                             onBlur={() => showRefs(v.name)} />
                    <button className="mini" title="查找引用" onClick={() => void showRefs(v.name)}>⌕</button></div></td>
                  <td>
                    <select className="input" value={v.binding ?? ''} onChange={(e) => patchVar(i, { binding: e.target.value })}>
                      <option value="">—</option>
                      {bindingOptions(v).map((o) => <option key={o.value} value={o.value}>{o.label}</option>)}
                    </select>
                  </td>
                  <td>
                    <input className="input" list="st-types" value={v.type} onChange={(e) => patchVar(i, { type: e.target.value })} />
                  </td>
                  <td><input className="input" value={v.init ?? ''} onChange={(e) => patchVar(i, { init: e.target.value })} /></td>
                  <td><input type="checkbox" checked={!!v.retain} onChange={(e) => patchVar(i, { retain: e.target.checked })} /></td>
                  <td><input type="checkbox" checked={!!v.constant} onChange={(e) => patchVar(i, { constant: e.target.checked })} /></td>
                  <td className="features">
                    {v.retain && <span className="chip">R</span>}
                    {v.constant && <span className="chip">C</span>}
                    {v.binding?.startsWith('dev:') && <span className="chip">DEV</span>}
                    {v.target && <span className="chip">TGT</span>}
                  </td>
                  <td><input className="input" value={v.comment ?? ''} onChange={(e) => patchVar(i, { comment: e.target.value })} /></td>
                  <td>
                    <select className="input" value={v.target ?? ''} disabled={v.scope !== 'VAR_INPUT'}
                            onChange={(e) => patchVar(i, { target: e.target.value })}>
                      <option value="">—</option>
                      {(v.type.toUpperCase() === 'BOOL' ? Array.from({ length: 16 }, (_, k) => `DO${k}`) : Array.from({ length: 8 }, (_, k) => `AO${k}`)).map((p) => <option key={p}>{p}</option>)}
                    </select>
                  </td>
                  <td className="num">{online[v.name]?.quality === 'good' ? online[v.name].value.toFixed(3) : (online[v.name]?.quality ?? '-')}</td>
                  <td><button className="mini" onClick={() => removeVar(i)}>×</button></td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
        {refs.length > 0 && (
          <div className="refs">
            <div className="node group">引用</div>
            {refs.map((r, i) => (
              <div key={i} className="msg" onClick={() => setErrorLine(r.line)}>
                <span className="ts">{r.pouName}:{r.line}</span> {r.text}
              </div>
            ))}
          </div>
        )}
      </div>
    );
  }

  function renderToolbox() {
    const q = toolboxQuery.trim().toLowerCase();
    type Item = { label: string; run: () => void; drag?: string };
    type TBNode = { title: string; items?: Item[]; children?: TBNode[] };
    const fbdItem = (t: string): Item => ({ label: t, drag: t, run: () => fbdApi.current?.addBlock(t) });
    const stItem = (label: string, code: string): Item => ({ label, drag: code, run: () => editorApi.current?.insert(code) });
    const nodes: TBNode[] = pou?.language === 'FBD'
      ? [
          { title: '位逻辑', items: ['AND', 'OR', 'XOR', 'NAND', 'NOT'].map(fbdItem) },
          { title: '比较', items: ['GT', 'LT', 'EQ'].map(fbdItem) },
          { title: '运算', items: ['ADD', 'SUB', 'MUL', 'DIV'].map(fbdItem) },
          { title: '定时/计数', items: ['TON', 'TOF', 'CTU', 'R_TRIG'].map(fbdItem) },
          { title: '变量', items: [{ label: '+ 输入变量', run: () => fbdApi.current?.addVar('input') }, { label: '+ 输出变量', run: () => fbdApi.current?.addVar('output') }] },
          { title: '程序段', items: [{ label: '插入网络注释', run: () => fbdApi.current?.addNote() }] },
        ]
      : [
          { title: '基本指令', children: [
            { title: '选择', items: [stItem('IF … END_IF', 'IF  THEN\n  \nEND_IF;\n'), stItem('CASE … END_CASE', 'CASE  OF\n  0: ;\nELSE\n  ;\nEND_CASE;\n')] },
            { title: '循环', items: [stItem('FOR … END_FOR', 'FOR i := 0 TO 9 DO\n  \nEND_FOR;\n'), stItem('WHILE … END_WHILE', 'WHILE  DO\n  \nEND_WHILE;\n')] },
            { title: '跳转', items: [stItem('RETURN', 'RETURN;')] },
          ]},
          { title: '位逻辑', items: ['AND', 'OR', 'XOR', 'NOT'].map((x) => stItem(x, ` ${x} `)) },
          { title: '运算', items: ['+', '-', '*', '/', 'MOD'].map((x) => stItem(x, ` ${x} `)) },
          { title: '功能', items: ['ABS', 'MIN', 'MAX', 'SEL', 'LIMIT'].map((x) => stItem(x, `${x}()`)) },
          { title: '程序段', items: [stItem('插入程序段注释', '(* 程序段 1 *)')] },
        ];
    const filter = (list: TBNode[]): TBNode[] => list.map((n) => {
      const items = (n.items ?? []).filter((it) => !q || it.label.toLowerCase().includes(q));
      const children = n.children ? filter(n.children) : undefined;
      return { ...n, items, children };
    }).filter((n) => (n.items?.length ?? 0) > 0 || (n.children?.length ?? 0) > 0);

    function renderNodes(list: TBNode[], path: string, depth: number) {
      return list.map((n) => {
        const key = `${path}/${n.title}`;
        const closed = closedGroups.includes(key) && !q;
        return (
          <div key={key} className="tb-node" style={{ paddingLeft: depth * 12 }}>
            <button className="tb-title" onClick={() => setClosedGroups((l) => (l.includes(key) ? l.filter((x) => x !== key) : [...l, key]))}>
              <span className="tb-caret">{closed ? '▸' : '▾'}</span>{n.title}
            </button>
            {!closed && (
              <>
                {(n.items ?? []).map((it) => (
                  <button key={it.label} className="tb-item" draggable={!!it.drag}
                          onDragStart={(e) => { if (it.drag) { e.dataTransfer.setData('text/plain', it.drag); e.dataTransfer.effectAllowed = 'copy'; } }}
                          onClick={it.run}>{it.label}</button>
                ))}
                {n.children && renderNodes(n.children, key, depth + 1)}
              </>
            )}
          </div>
        );
      });
    }
    return (
      <div className="toolbox">
        <input className="input" style={{ margin: 8, width: 'calc(100% - 16px)' }} placeholder="搜索指令…"
               value={toolboxQuery} onChange={(e) => setToolboxQuery(e.target.value)} />
        {renderNodes(filter(nodes), '', 0)}
      </div>
    );
  }

  function renderProperties() {
    if (selIec?.kind === 'task') {
      const t = tasks.find((x) => x.id === selIec.id);
      if (t) return (
        <div className="props">
          <dl>
            <dt>对象</dt><dd>任务</dd>
            <dt>名称</dt><dd>{t.name}</dd>
            <dt>类型</dt><dd>{t.kind}</dd>
            <dt>周期</dt><dd>{t.intervalMs} ms</dd>
            <dt>优先级</dt><dd>{t.priority}</dd>
            <dt>程序</dt><dd>{pous.find((p) => p.id === t.programId)?.name ?? '-'}</dd>
            <dt>启用</dt><dd>{t.enabled ? '是' : '否'}</dd>
          </dl>
          <div className="pane-actions">
            <button className="btn" onClick={() => setTasksOpen(true)}>编辑任务</button>
            <button className="btn" onClick={() => { setSelIec(null); }}>取消选择</button>
          </div>
        </div>
      );
    }
    if (selIec?.kind === 'tag') {
      const t = tags.find((x) => x.id === selIec.id);
      if (t) return (
        <div className="props">
          <dl>
            <dt>对象</dt><dd>全局标签</dd>
            <dt>名称</dt><dd>{t.name}</dd>
            <dt>类型</dt><dd>{t.type}</dd>
            <dt>地址</dt><dd className="mono">{t.address || '-'}</dd>
            <dt>设备点</dt><dd className="mono">{t.binding || '未映射'}</dd>
            <dt>注释</dt><dd>{t.comment || '-'}</dd>
            <dt>只读</dt><dd>{t.readonly ? '是' : '否'}</dd>
            <dt>保持</dt><dd>{t.retain ? '是' : '否'}</dd>
          </dl>
          <div className="pane-actions">
            <button className="btn" onClick={() => setTagsOpen(true)}>编辑标签</button>
            <button className="btn" onClick={() => { setSelIec(null); }}>取消选择</button>
          </div>
        </div>
      );
    }
    return (
      <div className="props">
        <dl>
          <dt>项目</dt><dd>{project?.name ?? '-'}</dd>
          <dt>项目 ID</dt><dd className="mono">{project?.id ?? '-'}</dd>
          <dt>POU</dt><dd>{pou ? `${pou.name} [${pou.kind}]` : '-'}</dd>
          <dt>语言</dt><dd>{pou?.language ?? 'ST'}</dd>
          <dt>设备 / POU</dt><dd>{devices.length} / {pous.length}</dd>
          <dt>程序包</dt><dd>{pkg ? `${Math.round(pkg.length * 0.75)} B` : '未编译'}</dd>
          <dt>控制器</dt><dd>{io ? '在线' : '离线'}</dd>
          <dt>API</dt><dd className="mono">{api.base}</dd>
        </dl>
        <div className="pane-actions">
          <button className="btn" onClick={() => void compile()} disabled={!project || busy}>编译项目</button>
          <button className="btn" onClick={() => void compile(true)} disabled={!project || busy}>强制重编</button>
          <button className="btn" onClick={download} disabled={!pkg}>导出 .nsc</button>
        </div>
      </div>
    );
  }

  function renderBottom() {
    if (bottomTab === 'watch') {
      return (
        <div className="msglist">
          <div className="pane-actions" style={{ padding: '4px 10px' }}>
            <span className="muted">扫描 {debug.scans} · PC {debug.pc} · 行 {lineMap[debug.pc] ?? '-'}</span>
            <button className="mini" onClick={async () => { try { await api.debugAction('pause'); setDebug((d) => ({ ...d, paused: true })); } catch (e) { setError((e as Error).message); } }}>暂停</button>
            <button className="mini" onClick={async () => { try { await api.debugAction('resume'); setDebug((d) => ({ ...d, paused: false })); } catch (e) { setError((e as Error).message); } }}>继续</button>
            <button className="mini" onClick={async () => { try { await api.debugAction('step'); setDebug((d) => ({ ...d, paused: false })); } catch (e) { setError((e as Error).message); } }}>单步</button>
            <button className="mini" onClick={async () => {
              const line = Number(window.prompt('断点源码行（与编辑器行号一致）', String(lineMap[debug.pc] ?? '')));
              if (!Number.isFinite(line)) return;
              const pc = lineMap.indexOf(line);
              if (pc < 0) { setError(`源码行 ${line} 没有对应指令，请先编译`); return; }
              try { await api.setBreakpoint(pc, !debug.breakpoints.includes(pc)); const d = await api.debugState(); setDebug(d); } catch (e) { setError((e as Error).message); }
            }}>断点</button>
            {debug.breakpoints.length > 0 && <span className="muted">BP {debug.breakpoints.join(',')}</span>}
            {debug.paused && <span className="chip">PAUSED</span>}
            <select className="input" value={watchAdd} onChange={(e) => setWatchAdd(e.target.value)}>
              <option value="">选择变量…</option>
              {variables.map((v) => <option key={v.id} value={v.name}>{v.name}</option>)}
            </select>
            <button className="btn" disabled={!watchAdd} onClick={() => { if (watchAdd && !watch.includes(watchAdd)) setWatch([...watch, watchAdd]); setWatchAdd(''); }}>添加到监视</button>
          </div>
          <table className="table">
            <thead><tr><th>名称</th><th>类型</th><th>位置</th><th>值</th><th>质量</th><th>写值/强制</th><th /></tr></thead>
            <tbody>
              {watch.map((n) => {
                const v = variables.find((x) => x.name === n);
                const o = online[n];
                const parts = (v?.binding ?? '').split(':');
                const writable = parts.length === 3 && parts[0] === 'dev';
                const wv = () => Number(watchVals[n]);
                return (
                  <tr key={n}><td>{n}</td><td>{v?.type ?? '-'}</td><td>{v?.binding || '内部'}</td>
                    <td className="num">{o?.quality === 'good' ? o.value.toFixed(3) : '-'}</td>
                    <td>{o?.quality ?? '未绑定'}</td>
                    <td>
                      <input className="input" style={{ width: 64 }} value={watchVals[n] ?? ''}
                             onChange={(e) => setWatchVals((m) => ({ ...m, [n]: e.target.value }))} />
                      {writable ? (
                        <>
                          <button className="mini" onClick={async () => { try { await api.writePoint(parts[1], parts[2], wv()); setMsg(`写入 ${n}`); } catch (e) { setError((e as Error).message); } }}>写</button>
                          <button className="mini" onClick={async () => { try { await api.forcePoint(parts[1], parts[2], wv()); setMsg(`强制 ${n}`); } catch (e) { setError((e as Error).message); } }}>强制</button>
                          <button className="mini" onClick={async () => { try { await api.unforcePoint(parts[1], parts[2]); setMsg(`取消强制 ${n}`); } catch (e) { setError((e as Error).message); } }}>取消</button>
                        </>
                      ) : ctrlVarsOk ? (
                        <>
                          <button className="mini" onClick={async () => { try { await api.setControllerVar(n, wv()); setMsg(`在线写 ${n}`); } catch (e) { setError((e as Error).message); } }}>写</button>
                          <button className="mini" onClick={async () => { try { await api.setControllerVar(n, wv(), true); setMsg(`强制 ${n}`); } catch (e) { setError((e as Error).message); } }}>强制</button>
                          <button className="mini" onClick={async () => { try { await api.setControllerVar(n, null, false, true); setMsg(`取消强制 ${n}`); } catch (e) { setError((e as Error).message); } }}>取消</button>
                        </>
                      ) : <span className="muted" title="控制器未升级 NSC v3 / vars API">控制器需升级</span>}
                      {ctrlVars[n]?.forced && <span className="chip">FORCED</span>}
                    </td>
                    <td><button className="mini" onClick={() => setWatch(watch.filter((x) => x !== n))}>×</button></td></tr>
                );
              })}
              {watch.length === 0 && <tr><td colSpan={7} className="empty">监视表为空</td></tr>}
            </tbody>
          </table>
        </div>
      );
    }
    if (bottomTab === 'references') {
      return (
        <div className="msglist">
          <div className="pane-actions" style={{ padding: '4px 10px' }}>
            <span className="muted">符号：{refSymbol || '-'}</span>
            <button className="btn" onClick={() => showRefs(pou?.name ?? '')} disabled={!pou}>查找当前 POU 引用</button>
          </div>
          {refs.length === 0 && <div className="empty">无引用</div>}
          {refs.map((r, i) => (
            <div key={i} className="msg" onDoubleClick={() => void openRef(r)} onClick={() => void openRef(r)}>
              <span className="ts">{r.pouName}:{r.line}</span><span>{r.text}</span>
            </div>
          ))}
        </div>
      );
    }
    if (bottomTab === 'online') {
      return (
        <div className="online-grid">
          {!io && <div className="empty">未连接控制器</div>}
          {io && (
            <>
              <table className="table compact">
                <thead><tr><th>AO</th><th>值</th><th>AI</th><th>值</th></tr></thead>
                <tbody>
                  {Array.from({ length: 8 }, (_, i) => (
                    <tr key={i}><td>AO{i}</td><td className="num">{io.ao?.[i]?.toFixed(3) ?? '-'}</td><td>AI{i}</td><td className="num">{io.ai?.[i]?.toFixed(3) ?? '-'}</td></tr>
                  ))}
                </tbody>
              </table>
              <table className="table compact">
                <thead><tr><th>DO</th><th>值</th><th>DI</th><th>值</th></tr></thead>
                <tbody>
                  {Array.from({ length: 8 }, (_, i) => (
                    <tr key={i}><td>DO{i}</td><td>{io.do?.[i] ? 'TRUE' : 'FALSE'}</td><td>DI{i}</td><td>{io.di?.[i] ? 'TRUE' : 'FALSE'}</td></tr>
                  ))}
                </tbody>
              </table>
            </>
          )}
        </div>
      );
    }
    if (bottomTab === 'diagnostics') {
      return (
        <div className="msglist">
          {diags.length === 0 && <div className="empty">无诊断</div>}
          {diags.map((d, i) => (
            <div key={i} className={`msg ${d.severity === 0 ? 'error' : 'warn'}`} onClick={() => setErrorLine(d.line)}>
              <span className="ts">{d.line}:{d.col}</span><span>{d.code}: {d.message}</span>
            </div>
          ))}
        </div>
      );
    }
    const errs = messages.filter((m) => m.severity === 0).length;
    const warns = messages.length - errs;
    function jump(dir: number) {
      if (messages.length === 0) return;
      const next = (msgIndex + dir + messages.length) % messages.length;
      setMsgIndex(next);
      void openMessage(messages[next]);
    }
    return (
      <div className="msglist">
        {messages.length > 0 && (
          <div className="msg-toolbar">
            <span className="err">错误 {errs}</span><span className="warn">警告 {warns}</span>
            <button className="mini" onClick={() => jump(-1)}>上一条</button>
            <button className="mini" onClick={() => jump(1)}>下一条</button>
          </div>
        )}
        {messages.length === 0 && <div className="empty">编译后在此显示消息</div>}
        {messages.map((m, i) => (
          <div key={i} className={`msg ${m.severity === 0 ? 'error' : 'warn'}`} onDoubleClick={() => openMessage(m)} onClick={() => openMessage(m)}>
            <span className="ts">{m.pou}:{m.line}:{m.col}</span><span>{m.code}: {m.message}</span>
          </div>
        ))}
      </div>
    );
  }

  return (
    <div className="wb">
      <header className="wb-menubar">
        <div className="wb-brand"><span className="logo">N</span><span>NEXUS DCS</span><span className="wb-version">ENGINEERING 0.2.5</span></div>
        <nav className="wb-menu">
          <button>文件</button><button>编辑</button><button>视图</button><button>在线</button><button>工具</button>
        </nav>
        <span className="spacer" />
        {alarms.length > 0 && <button className="wb-alarm" onClick={() => setAlarmOpen(true)}>报警 {alarms.length}</button>}
        {token ? <span className="wb-user">{role || '已登录'}</span> : <button className="btn ghost" onClick={() => setLoginOpen(true)}>登录</button>}
        {token && <button className="btn ghost" onClick={logoutPlatform}>退出</button>}
        <button className="btn ghost" onClick={onBack}>返回控制器工程站</button>
      </header>

      <div className="wb-cmdbar">
        <div className="cmd-group"><span className="cmd-label">项目</span>
          <button className="btn" onClick={newProject}>新建项目</button>
          <button className="btn" onClick={() => importRef.current?.click()}>导入</button>
          <button className="btn" onClick={exportProject} disabled={!project}>导出</button>
        </div>
        <div className="cmd-group"><span className="cmd-label">编辑</span>
          <button className="btn" onClick={newPou} disabled={!project}>新建 POU</button>
          <button className="btn" onClick={save} disabled={!pou || busy}>保存</button>
          <button className="btn" onClick={() => void showRefs(pou?.name ?? '')} disabled={!pou}>引用</button>
          <button className="btn" onClick={() => setSearchOpen(true)} disabled={!project}>搜索</button>
        </div>
        <div className="cmd-group"><span className="cmd-label">构建</span>
          <button className="btn primary" onClick={() => void compile()} disabled={!project || busy}>编译项目</button>
          <button className="btn" onClick={() => void compile(true)} disabled={!project || busy} title="忽略缓存">重编</button>
          <button className="btn" onClick={download} disabled={!pkg}>下载 .nsc</button>
          <button className="btn primary" onClick={downloadToController} disabled={!pou || busy}>下载到控制器</button>
          <button className="btn" onClick={compareDownload} disabled={!pou || busy}>比较</button>
          <button className="btn" onClick={rollback} disabled={!project || busy}>回滚</button>
        </div>
        <div className="cmd-group"><span className="cmd-label">管理</span>
          <button className="btn" onClick={() => setVersionsOpen(true)} disabled={!project}>版本</button>
          <button className="btn" onClick={() => setLibraryOpen(true)} disabled={!project}>库</button>
          <button className="btn" onClick={() => setSettingsOpen(true)}>设置</button>
          <button className="btn" onClick={() => setLicenseOpen(true)}>许可</button>
          <button className="btn" onClick={() => setIoMapOpen(true)} disabled={!project}>IO 映射</button>
          <button className="btn" onClick={() => setDiagOpen(true)}>运行诊断</button>
          {role === 'admin' && <button className="btn" onClick={() => setUsersOpen(true)}>用户</button>}
        </div>
        <span className="spacer" />
        <input ref={importRef} type="file" accept=".json,.nxexport.json" hidden
               onChange={(e) => { const f = e.target.files?.[0]; if (f) importProject(f); e.target.value = ''; }} />
        {msg && <span className="muted">{msg}</span>}
        {error && <span className="err">{error}</span>}
      </div>

      <div className="wb-main" style={{ gridTemplateColumns: `${collapsed.left ? 28 : leftW}px 5px minmax(0, 1fr) 5px ${collapsed.right ? 28 : rightW}px` }}>
        <aside className={`wb-tree ${collapsed.left ? 'collapsed' : ''}`}>
          {collapsed.left && <button className="wb-rail" title="展开项目树" onClick={() => setCollapsed({ ...collapsed, left: false })}>›</button>}
          <div className="pane-head">项目 <span className="badge">{projects.length}</span><span className="spacer" /><button className="mini" title="折叠" onClick={() => setCollapsed({ ...collapsed, left: true })}>‹</button></div>
          <div className="tree-scroll">
            <ul className="list tree-projects">
              {projects.map((p) => {
                const pOpen = expandedProjects.includes(p.id);
                return (
                  <li key={p.id}>
                    <div className={`tree-row project depth0 ${project?.id === p.id ? 'selected' : ''}`}
                         onClick={() => { if (project?.id !== p.id) void selectProject(p); setExpandedProjects((l) => (l.includes(p.id) ? l : [...l, p.id])); }}
                         onContextMenu={(e) => { e.preventDefault(); e.stopPropagation(); setCtx({ x: e.clientX, y: e.clientY, kind: 'project', id: p.id }); }}>
                      <span className="tree-caret" onClick={(e) => { e.stopPropagation(); setExpandedProjects((l) => (l.includes(p.id) ? l.filter((x) => x !== p.id) : [...l, p.id])); }}>{pOpen ? '▾' : '▸'}</span>
                      <span className="tree-ico">▣</span><span className="name">{p.name}</span>
                    </div>
                    {pOpen && (
                      <div className="tree-children">
                        <div className="tree-group" onClick={() => setCollapsedGroups((l) => (l.includes('dev') ? l.filter((x) => x !== 'dev') : [...l, 'dev']))}>
                          <span className="tree-caret">{collapsedGroups.includes('dev') ? '▸' : '▾'}</span>
                          <span>设备</span><span className="badge">{devices.length}</span>
                          <button className="mini" title="添加设备" onClick={(e) => { e.stopPropagation(); openAddDevice(); }}>＋</button>
                        </div>
                        {!collapsedGroups.includes('dev') && devices.map((d) => {
                          const dOpen = expandedDevices.includes(d.id);
                          const pointCount = pointOpts.filter((o) => o.value.startsWith(`dev:${d.id}:`)).length;
                          return (
                            <div key={d.id}>
                              <div className="tree-row device depth1" onClick={() => openEditDevice(d)}
                                   onContextMenu={(e) => { e.preventDefault(); e.stopPropagation(); setCtx({ x: e.clientX, y: e.clientY, kind: 'device', id: d.id }); }}>
                                <span className="tree-caret" onClick={(e) => { e.stopPropagation(); setExpandedDevices((l) => (l.includes(d.id) ? l.filter((x) => x !== d.id) : [...l, d.id])); }}>{dOpen ? '▾' : '▸'}</span>
                                <span className="tree-ico">▤</span><span className="name">{d.name}</span>
                              </div>
                              {dOpen && (
                                <div className="tree-sub">
                                  <div className="tree-row depth2" onClick={() => setPointsDevice(d)}><span className="tree-ico">·</span>点表 ({pointCount})</div>
                                  <div className="tree-row depth2 muted"><span className="tree-ico">·</span>协议 {d.protocol}</div>
                                  <div className="tree-row depth2" onClick={() => setIoMapOpen(true)}><span className="tree-ico">·</span>IO 映射</div>
                                  <div className="tree-row depth2" onClick={() => setHardwareDevice(d)}><span className="tree-ico">·</span>机架 / 模块</div>
                                  <div className="tree-row depth2" onClick={() => openEditDevice(d)}><span className="tree-ico">·</span>设备属性/诊断</div>
                                </div>
                              )}
                            </div>
                          );
                        })}
                        <div className="tree-group" onClick={() => setCollapsedGroups((l) => (l.includes('plc') ? l.filter((x) => x !== 'plc') : [...l, 'plc']))}>
                          <span className="tree-caret">{collapsedGroups.includes('plc') ? '▸' : '▾'}</span>
                          <span>PLC 逻辑</span>
                        </div>
                        {!collapsedGroups.includes('plc') && (
                          <>
                            <div className="tree-group sub" onClick={() => setCollapsedGroups((l) => (l.includes('pou') ? l.filter((x) => x !== 'pou') : [...l, 'pou']))}>
                              <span className="tree-caret">{collapsedGroups.includes('pou') ? '▸' : '▾'}</span><span>程序</span><span className="badge">{pous.length}</span>
                            </div>
                            {!collapsedGroups.includes('pou') && pous.map((p2) => (
                              <div key={p2.id} className={`tree-row pou depth2 ${pou?.id === p2.id ? 'selected' : ''}`} onClick={() => selectPou(p2)}
                                   onContextMenu={(e) => { e.preventDefault(); e.stopPropagation(); setCtx({ x: e.clientX, y: e.clientY, kind: 'pou', id: p2.id }); }}>
                                <span className="tree-ico">{p2.kind === 'PROGRAM' ? '▤' : p2.kind === 'INSTANCE_DB' ? '▥' : 'ƒ'}</span>
                                <span className="name">{p2.name}</span>
                              </div>
                            ))}
                            <div className="tree-group sub" onClick={() => setCollapsedGroups((l) => (l.includes('task') ? l.filter((x) => x !== 'task') : [...l, 'task']))}>
                              <span className="tree-caret">{collapsedGroups.includes('task') ? '▸' : '▾'}</span><span>任务</span><span className="badge">{tasks.length}</span>
                              <button className="mini" title="任务配置" onClick={(e) => { e.stopPropagation(); setTasksOpen(true); }}>＋</button>
                            </div>
                            {!collapsedGroups.includes('task') && tasks.map((t) => (
                              <div key={t.id} className={`tree-row task depth2 ${selIec?.kind === 'task' && selIec.id === t.id ? 'selected' : ''}`}
                                   onClick={() => { setSelIec({ kind: 'task', id: t.id }); setInspectorTab('properties'); }}>
                                <span className="tree-ico">◷</span><span className="name">{t.name}</span>
                              </div>
                            ))}
                            <div className="tree-group sub" onClick={() => setCollapsedGroups((l) => (l.includes('tag') ? l.filter((x) => x !== 'tag') : [...l, 'tag']))}>
                              <span className="tree-caret">{collapsedGroups.includes('tag') ? '▸' : '▾'}</span><span>全局标签</span><span className="badge">{tags.length}</span>
                              <button className="mini" title="全局标签" onClick={(e) => { e.stopPropagation(); setTagsOpen(true); }}>＋</button>
                            </div>
                            {!collapsedGroups.includes('tag') && tags.map((t) => (
                              <div key={t.id} className={`tree-row tag depth2 ${selIec?.kind === 'tag' && selIec.id === t.id ? 'selected' : ''}`}
                                   onClick={() => { setSelIec({ kind: 'tag', id: t.id }); setInspectorTab('properties'); }}>
                                <span className="tree-ico">#</span><span className="name">{t.name}</span>
                              </div>
                            ))}
                          </>
                        )}
                        <div className="tree-row depth1" onClick={() => setLibraryOpen(true)}><span className="tree-ico">▦</span>库管理器</div>
                        <div className="tree-row depth1" onClick={() => setVersionsOpen(true)}><span className="tree-ico">◷</span>版本</div>
                      </div>
                    )}
                  </li>
                );
              })}
            </ul>
          </div>
        </aside>

        <div className="splitter" onPointerDown={(e) => startResize('left', e)} />
        <section className="wb-center">
          <div className="wb-tabs">
            {openPous.map((t) => (
              <div key={t.id} className={`wb-tab ${pou?.id === t.id ? 'active' : ''}`} onClick={() => selectPou(t)}>
                <span>{t.name} <em>[{t.kind}]</em></span>
                {dirtyIds.includes(t.id) && <span className="dirty-dot" title="未保存">●</span>}
                <button className="tab-x" onClick={(e) => { e.stopPropagation(); closeTab(t); }}>×</button>
              </div>
            ))}
            {openPous.length === 0 && <span className="tab-empty">无打开对象</span>}
          </div>
          {pou && (
            <div className={`decl-pane ${declCollapsed ? 'collapsed' : ''}`} style={{ height: declCollapsed ? 30 : declH }}>
              <div className="decl-pane-head">
                <span>声明</span><span className="muted">{pou.name}</span>
                <span className="spacer" />
                <button className="mini" title={declCollapsed ? '展开声明' : '折叠声明'} onClick={() => setDeclCollapsed(!declCollapsed)}>{declCollapsed ? '▾' : '▴'}</button>
              </div>
              {!declCollapsed && <div className="decl-pane-body">{renderVariables()}</div>}
            </div>
          )}
          {pou && !declCollapsed && <div className="splitter-h" onPointerDown={(e) => startResizeDecl(e)} />}
          {pou && pou.language !== 'FBD' && (
            <div className="editor-subtabs">
              <button className={editorView === 'impl' ? 'on' : ''} onClick={() => setEditorView('impl')}>实现</button>
              <button className={editorView === 'decl' ? 'on' : ''} onClick={() => setEditorView('decl')}>声明</button>
              <span className="muted">声明由上方声明表生成</span>
            </div>
          )}
          <div className="wb-editor"
               onDragOver={(e) => { if (pou) e.preventDefault(); }}
               onDrop={(e) => {
                 if (!pou) return;
                 const text = e.dataTransfer.getData('text/plain');
                 if (!text) return;
                 e.preventDefault();
                 if (pou.language === 'FBD') fbdApi.current?.addBlock(text);
                 else editorApi.current?.insert(text);
               }}>
            {!pou && <div className="empty">在左侧选择 POU</div>}
            {pou && pou.language === 'FBD' && (
              <FbdEditor
                value={(() => { try { return JSON.parse(pou.body) as FbdDoc; } catch { return blankFbd(pou.name); } })()}
                busy={busy}
                palette={false}
                onReady={(api) => { fbdApi.current = api; }}
                onChange={(doc) => { setPou({ ...pou, body: JSON.stringify(doc, null, 2) }); markDirty(); }}
                onGenerate={(doc) => { setPou({ ...pou, body: JSON.stringify(doc, null, 2) }); markDirty(); setMsg('FBD 已更新，请编译'); }}
                onDownload={() => { /* 平台模式通过下载按钮 */ }}
              />
            )}
            {pou && pou.language !== 'FBD' && editorView === 'decl' && (
              <div className="decl-view">
                <pre>{splitPouBody(pou.body).header}</pre>
                <pre>{splitPouBody(pou.body).decl || '（无声明，请在上方声明表添加）'}</pre>
              </div>
            )}
            {pou && pou.language !== 'FBD' && editorView === 'impl' && (
              <StEditor value={splitPouBody(pou.body).impl} errorLine={errorLine}
                        variables={variables.map((v) => v.name)}
                        onReady={(a) => { editorApi.current = a; }}
                        diagnostics={diags.map((d) => ({ line: d.line, col: d.col, message: d.message, severity: d.severity }))}
                        onChange={(v) => { const p = splitPouBody(pou.body); setPou({ ...pou, body: joinPouBody(p.header, p.decl, v) }); markDirty(); }} />
            )}
          </div>
          <div className={`wb-bottom ${collapsed.bottom ? 'collapsed' : ''}`} style={{ height: collapsed.bottom ? 30 : 190 }}>
            <div className="wb-bottom-tabs">
              <button className={bottomTab === 'messages' ? 'on' : ''} onClick={() => setBottomTab('messages')}>编译消息 <span className="badge">{messages.length}</span></button>
              <button className={bottomTab === 'diagnostics' ? 'on' : ''} onClick={() => setBottomTab('diagnostics')}>诊断 <span className="badge">{diags.length}</span></button>
              <button className={bottomTab === 'online' ? 'on' : ''} onClick={() => setBottomTab('online')}>在线值</button>
              <button className={bottomTab === 'references' ? 'on' : ''} onClick={() => setBottomTab('references')}>交叉引用 <span className="badge">{refs.length}</span></button>
              <button className={bottomTab === 'watch' ? 'on' : ''} onClick={() => setBottomTab('watch')}>监视表 <span className="badge">{watch.length}</span></button>
              <span className="spacer" />
              <span className="muted">{io ? '控制器在线' : '控制器离线'} · 1.5s</span>
              <button className="mini" title={collapsed.bottom ? '展开面板' : '折叠面板'} onClick={() => setCollapsed({ ...collapsed, bottom: !collapsed.bottom })}>{collapsed.bottom ? '▴' : '▾'}</button>
            </div>
            <div className="wb-bottom-body">{renderBottom()}</div>
          </div>
        </section>
        <div className="splitter" onPointerDown={(e) => startResize('right', e)} />

        <aside className={`wb-inspector ${collapsed.right ? 'collapsed' : ''}`}>
          {collapsed.right && <button className="wb-rail" title="展开检查器" onClick={() => setCollapsed({ ...collapsed, right: false })}>‹</button>}
          <div className="wb-pane-tabs"><span className="spacer" />
            <button className={inspectorTab === 'toolbox' ? 'on' : ''} onClick={() => setInspectorTab('toolbox')}>工具箱</button>
            <button className={inspectorTab === 'properties' ? 'on' : ''} onClick={() => setInspectorTab('properties')}>属性</button>
            <button className="mini" title="折叠" onClick={() => setCollapsed({ ...collapsed, right: true })}>›</button>
          </div>
          <div className="inspector-scroll">
            {inspectorTab === 'properties' ? renderProperties() : renderToolbox()}
          </div>
        </aside>
      </div>

      <footer className="wb-status">
        <span className={`status-dot ${io ? 'online' : ''}`} />
        <span>{io ? '控制器在线' : '控制器离线'}</span>
        <span>周期 1.5s</span>
        <span className="sepv">|</span>
        <span>{project?.name ?? '无项目'}</span>
        <span>{pou ? `${pou.name} [${pou.kind}]` : '无对象'}</span>
        <span className="spacer" />
        {dirtyIds.length > 0 && <span className="dirty-hint">未保存</span>}
        <span>{token ? (role || '已登录') : '本地模式'}</span>
        <span>v0.2.5</span>
        <span className="mono">{api.base}</span>
      </footer>

      {ctx && (
        <div className="ctx-menu" style={{ left: ctx.x, top: ctx.y }} onClick={(e) => e.stopPropagation()}>
          {ctx.kind === 'project' && (
            <>
              <button onClick={() => { const p = projects.find((x) => x.id === ctx.id); if (p) void selectProject(p); setCtx(null); }}>打开项目</button>
              <button onClick={() => { const p = projects.find((x) => x.id === ctx.id); if (p) { void selectProject(p).then(() => exportProject()); } setCtx(null); }}>导出工程</button>
              <button onClick={() => { setVersionsOpen(true); setCtx(null); }}>版本…</button>
            </>
          )}
          {ctx.kind === 'device' && (
            <>
              <button onClick={() => { const d = devices.find((x) => x.id === ctx.id); if (d) openEditDevice(d); setCtx(null); }}>编辑设备</button>
              <button onClick={() => { const d = devices.find((x) => x.id === ctx.id); if (d) setPointsDevice(d); setCtx(null); }}>点表</button>
              <button className="danger" onClick={() => { const d = devices.find((x) => x.id === ctx.id); if (d) void removeDevice(d); setCtx(null); }}>删除设备</button>
            </>
          )}
          {ctx.kind === 'pou' && (
            <>
              <button onClick={() => { const p = pous.find((x) => x.id === ctx.id); if (p) void selectPou(p); setCtx(null); }}>打开</button>
              <button onClick={() => { const p = pous.find((x) => x.id === ctx.id); if (p) void renamePou(p); setCtx(null); }}>重命名</button>
              <button className="danger" onClick={() => { const p = pous.find((x) => x.id === ctx.id); if (p) void deletePouById(p); setCtx(null); }}>删除</button>
            </>
          )}
        </div>
      )}

      {tasksOpen && project && (
        <TasksDialog project={project} pous={pous} onClose={() => setTasksOpen(false)}
                     onChanged={() => { if (project) void api.listTasks(project.id).then((r) => setTasks(r.tasks ?? [])); }} />
      )}
      {searchOpen && project && (
        <SearchDialog project={project} onClose={() => setSearchOpen(false)}
                      onChanged={() => { if (project) void selectProject(project); }}
                      onOpen={(pouId, line) => {
                        const target = pous.find((p) => p.id === pouId);
                        if (target) { void selectPou(target); setErrorLine(line); }
                        setSearchOpen(false);
                      }} />
      )}
      {ioMapOpen && project && (
        <IOMapDialog project={project} onClose={() => setIoMapOpen(false)} />
      )}
      {tagsOpen && project && (
        <TagsDialog project={project} onClose={() => setTagsOpen(false)}
                    onChanged={() => { if (project) void api.listTags(project.id).then((r) => setTags(r.tags ?? [])); }} />
      )}

      {loginOpen && (
        <div className="modal-mask">
          <div className="modal">
            <div className="modal-title">平台登录</div>
            <label>用户名<input className="input" value={username} onChange={(e) => setUsername(e.target.value)} /></label>
            <label>密码<input className="input" type="password" value={password} onChange={(e) => setPassword(e.target.value)} /></label>
            <div className="modal-actions">
              <button className="btn" onClick={() => setLoginOpen(false)}>取消</button>
              <button className="btn primary" onClick={loginPlatform}>登录</button>
            </div>
          </div>
        </div>
      )}

      {deviceOpen && (
        <DeviceDialog device={deviceDraft} onSave={saveDevice} onCancel={() => setDeviceOpen(false)} />
      )}
      {preview && (
        <div className="modal-mask">
          <div className="modal" style={{ width: 520 }}>
            <div className="modal-title">下载前比较</div>
            <table className="table">
              <tbody>
                <tr><th>程序</th><td>{preview.pou}</td></tr>
                <tr><th>新包输入/输出</th><td>{preview.inputs} / {preview.outputs}</td></tr>
                <tr><th>新包大小</th><td>{preview.packageBytes} B</td></tr>
                <tr><th>控制器活动 ID</th><td>{preview.controller?.active ?? '-'}</td></tr>
                <tr><th>控制器槽位</th><td>{(preview.controller?.slots ?? []).find((s: any) => s.active)?.input ?? '-'} 入 / {(preview.controller?.slots ?? []).find((s: any) => s.active)?.output ?? '-'} 出</td></tr>
                <tr><th>代码 CRC</th><td>{preview.crc ?? '-'} / 控制器 {(preview.controller?.slots ?? []).find((s: any) => s.active)?.crc ?? '-'}
                  {(() => { const a = (preview.controller?.slots ?? []).find((s: any) => s.active)?.crc; return a !== undefined && a === preview.crc ? '（相同）' : '（不同）'; })()}</td></tr>
              </tbody>
            </table>
            {(preview.diff ?? []).length > 0 && (
              <div className="diff-view">
                <div className="modal-title" style={{ marginTop: 8 }}>与上次下载的差异</div>
                {(preview.diff ?? []).map((d: any, i: number) => (
                  <div key={i} className={`diff-line ${d.kind}`}>
                    <span className="ts">{d.kind === 'add' ? '+' : d.kind === 'del' ? '-' : ' '}</span>
                    <span>{d.text}</span>
                  </div>
                ))}
              </div>
            )}
            <div className="modal-actions"><button className="btn" onClick={() => setPreview(null)}>关闭</button></div>
          </div>
        </div>
      )}
      {hardwareDevice && (
        <HardwareDialog device={hardwareDevice} onClose={() => setHardwareDevice(null)} />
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
      {diagOpen && <DiagnosticsDialog projectId={project?.id} onClose={() => setDiagOpen(false)} />}
    </div>
  );
}
