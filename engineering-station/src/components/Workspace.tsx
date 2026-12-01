import { useEffect, useMemo, useRef, useState } from 'react';
import { api, IoSnapshot, Program, Reconcile } from '../services/api';
import { useSession } from '../stores/session';
import ProjectTree from './ProjectTree';
import StEditor from './StEditor';
import Inspector from './Inspector';
import BottomPanel, { Msg } from './BottomPanel';
import FbdEditor from './FbdEditor';
import PlatformWorkspace from './PlatformWorkspace';
import {
  blankFbd, blankProject, DEFAULT_ST, loadProject, Project, ProjectBlock, saveProject, uid,
} from '../model/project';
import { openProjectDialog, saveProjectDialog } from '../services/files';

const LS_KEY = 'nexus.dcs.project';

export default function Workspace() {
  const { base, username, role, clear } = useSession();
  const [project, setProject] = useState<Project>(() => {
    try {
      const raw = localStorage.getItem(LS_KEY);
      return raw ? loadProject(raw) : blankProject(base);
    } catch { return blankProject(base); }
  });
  const [openIds, setOpenIds] = useState<string[]>(() => (project.blocks[0] ? [project.blocks[0].id] : []));
  const [activeId, setActiveId] = useState<string>(project.blocks[0]?.id ?? '');
  const [history, setHistory] = useState<{ past: Project[]; future: Project[] }>({ past: [], future: [] });
  const [managerPrograms, setManagerPrograms] = useState<Program[]>([]);
  const [selectedProgram, setSelectedProgram] = useState<Program | null>(null);
  const [messages, setMessages] = useState<Msg[]>([]);
  const [bottomTab, setBottomTab] = useState<'messages' | 'online'>('messages');
  const [io, setIo] = useState<IoSnapshot | null>(null);
  const [sync, setSync] = useState<Reconcile | null>(null);
  const [online, setOnline] = useState(true);
  const [busy, setBusy] = useState(false);
  const [compiling, setCompiling] = useState(false);
  const [errorLine, setErrorLine] = useState<number | undefined>(undefined);
  const [platformMode, setPlatformMode] = useState(false);
  const [inputs, setInputs] = useState<string[]>([]);
  const [outputs, setOutputs] = useState<string[]>([]);

  const activeBlock = project.blocks.find((b) => b.id === activeId) ?? null;

  function log(level: Msg['level'], text: string) {
    const ts = new Date().toLocaleTimeString();
    setMessages((m) => [{ level, text, ts }, ...m].slice(0, 200));
  }

  useEffect(() => {
    localStorage.setItem(LS_KEY, saveProject(project));
  }, [project]);

  async function refreshPrograms() {
    try {
      const r = await api.programs();
      setManagerPrograms(r.programs);
      setSelectedProgram((cur) => (cur ? r.programs.find((p) => p.id === cur.id) ?? null : null));
    } catch (e) {
      log('error', `刷新控制器程序失败：${(e as Error).message}`);
    }
  }

  useEffect(() => {
    refreshPrograms();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    if (!online) return;
    let stop = false;
    async function tick() {
      try {
        const [s, r] = await Promise.all([api.io(), api.reconcile()]);
        if (!stop) { setIo(s); setSync(r); }
      } catch { /* offline */ }
    }
    tick();
    const t = setInterval(tick, 1500);
    return () => { stop = true; clearInterval(t); };
  }, [online]);

  function applyProject(next: Project, record = true) {
    if (record) {
      setHistory((h) => ({ past: [...h.past, project].slice(-50), future: [] }));
    }
    setProject(next);
  }

  function updateBlock(id: string, patch: Partial<ProjectBlock>, record = false) {
    const next = { ...project, blocks: project.blocks.map((b) => (b.id === id ? { ...b, ...patch } : b)) };
    applyProject(next, record);
  }

  function undo() {
    setHistory((h) => {
      if (h.past.length === 0) return h;
      const prev = h.past[h.past.length - 1];
      setProject(prev);
      setOpenIds((ids) => ids.filter((id) => prev.blocks.some((b) => b.id === id)));
      setActiveId((id) => (prev.blocks.some((b) => b.id === id) ? id : prev.blocks[0]?.id ?? ''));
      return { past: h.past.slice(0, -1), future: [project, ...h.future].slice(0, 50) };
    });
  }

  function redo() {
    setHistory((h) => {
      if (h.future.length === 0) return h;
      const next = h.future[0];
      setProject(next);
      setOpenIds((ids) => ids.filter((id) => next.blocks.some((b) => b.id === id)));
      setActiveId((id) => (next.blocks.some((b) => b.id === id) ? id : next.blocks[0]?.id ?? ''));
      return { past: [...h.past, project].slice(-50), future: h.future.slice(1) };
    });
  }

  useEffect(() => {
    function onKey(e: KeyboardEvent) {
      const el = e.target as HTMLElement;
      if (el.closest('.monaco-editor') || ['INPUT', 'TEXTAREA', 'SELECT'].includes(el.tagName)) return;
      if (!(e.ctrlKey || e.metaKey)) return;
      if (e.key.toLowerCase() === 'z') {
        e.preventDefault();
        if (e.shiftKey) redo(); else undo();
      } else if (e.key.toLowerCase() === 'y') {
        e.preventDefault();
        redo();
      }
    }
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  });

  function openBlock(b: ProjectBlock) {
    setOpenIds((ids) => (ids.includes(b.id) ? ids : [...ids, b.id]));
    setActiveId(b.id);
    setErrorLine(undefined);
  }

  function closeTab(id: string) {
    setOpenIds((ids) => {
      const next = ids.filter((x) => x !== id);
      if (activeId === id) setActiveId(next[next.length - 1] ?? '');
      return next;
    });
  }

  function newProject() {
    if (!window.confirm('新建项目会丢弃当前未保存内容，继续？')) return;
    const p = blankProject(base);
    applyProject(p);
    setOpenIds(p.blocks[0] ? [p.blocks[0].id] : []);
    setActiveId(p.blocks[0]?.id ?? '');
    log('info', `已新建项目 ${p.name}`);
  }

  async function openProject() {
    try {
      const f = await openProjectDialog();
      if (!f) return;
      const p = loadProject(f.text);
      applyProject(p);
      setOpenIds(p.blocks[0] ? [p.blocks[0].id] : []);
      setActiveId(p.blocks[0]?.id ?? '');
      log('info', `已打开项目 ${p.name}（${f.name}）`);
    } catch (e) {
      log('error', `打开失败：${(e as Error).message}`);
    }
  }

  async function downloadProject() {
    try {
      const name = await saveProjectDialog(project.name, saveProject(project));
      if (name) log('info', `已保存项目 ${name}`);
    } catch (e) {
      log('error', `保存失败：${(e as Error).message}`);
    }
  }

  function addBlock(lang: 'st' | 'fbd') {
    const name = window.prompt(`新 ${lang.toUpperCase()} 程序块名称`, lang === 'st' ? 'NewProgram' : 'NewFBD');
    if (!name) return;
    const b: ProjectBlock = lang === 'st'
      ? { id: uid('blk'), name, language: 'st', source: DEFAULT_ST }
      : { id: uid('blk'), name, language: 'fbd', source: '', fbd: blankFbd(name) };
    applyProject({ ...project, blocks: [...project.blocks, b] });
    openBlock(b);
  }

  function renameBlock(b: ProjectBlock) {
    const name = window.prompt('重命名程序块', b.name);
    if (name) updateBlock(b.id, { name }, true);
  }

  function deleteBlock(b: ProjectBlock) {
    if (!window.confirm(`删除程序块 ${b.name}？`)) return;
    applyProject({ ...project, blocks: project.blocks.filter((x) => x.id !== b.id) });
    closeTab(b.id);
  }

  function parseLine(msg: string): number | undefined {
    const m = msg.match(/(\d+):\d+:/) || msg.match(/(\d+):/);
    return m ? Number(m[1]) : undefined;
  }

  async function compileCurrent(): Promise<string | null> {
    if (!activeBlock) return null;
    setCompiling(true);
    setErrorLine(undefined);
    try {
      if (activeBlock.language === 'fbd') {
        const r = await api.compileFbd(activeBlock.fbd ?? blankFbd(activeBlock.name));
        log('info', `FBD 编译成功${r.warnings.length ? `（${r.warnings.length} 提示）` : ''}`);
        return r.st;
      }
      const r = await api.compile(activeBlock.source);
      log('info', `编译成功：${r.instructions} 指令，${r.inputs} 入 / ${r.outputs} 出`);
      return null;
    } catch (e) {
      const msg = (e as Error).message;
      setErrorLine(parseLine(msg));
      log('error', `编译失败：${msg}`);
      setBottomTab('messages');
      return null;
    } finally {
      setCompiling(false);
    }
  }

  async function compileOnly() {
    const st = await compileCurrent();
    if (st && activeBlock) {
      updateBlock(activeBlock.id, { source: st });
      log('info', 'FBD 已转换为 ST');
    }
  }

  async function downloadFbdDoc(doc: import('../model/project').FbdDoc) {
    if (!activeBlock) return;
    setBusy(true);
    try {
      const r = await api.compileFbd(doc);
      const c = await api.compile(r.st);
      const bin = atob(c.package);
      const bytes = new Uint8Array(bin.length);
      for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
      const p = await api.upload(new File([bytes], `${activeBlock.name}.nsc`), activeBlock.name, '');
      await api.activate(p.id);
      updateBlock(activeBlock.id, { source: r.st });
      log('info', `已下载到控制器：${p.id}`);
      await refreshPrograms();
      setSelectedProgram(p);
    } catch (e) {
      log('error', `下载失败：${(e as Error).message}`);
    } finally {
      setBusy(false);
    }
  }

  async function downloadCurrent() {
    if (!activeBlock) return;
    setBusy(true);
    try {
      let pkgBase64: string;
      if (activeBlock.language === 'fbd') {
        const r = await api.compileFbd(activeBlock.fbd ?? blankFbd(activeBlock.name));
        const c = await api.compile(r.st);
        pkgBase64 = c.package;
        updateBlock(activeBlock.id, { source: r.st });
      } else {
        const c = await api.compile(activeBlock.source);
        pkgBase64 = c.package;
      }
      const bin = atob(pkgBase64);
      const bytes = new Uint8Array(bin.length);
      for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
      const p = await api.upload(new File([bytes], `${activeBlock.name}.nsc`), activeBlock.name, '');
      await api.activate(p.id);
      log('info', `已下载到控制器：${p.id}`);
      await refreshPrograms();
      setSelectedProgram(p);
    } catch (e) {
      const msg = (e as Error).message;
      setErrorLine(parseLine(msg));
      log('error', `下载失败：${msg}`);
    } finally {
      setBusy(false);
    }
  }

  async function uploadFile(f: File) {
    setBusy(true);
    try {
      const p = await api.upload(f, f.name.replace(/\.nsc$/i, ''), '');
      log('info', `已上传控制器程序 ${p.id}`);
      await refreshPrograms();
      setSelectedProgram(p);
    } catch (e) {
      log('error', `上传失败：${(e as Error).message}`);
    } finally {
      setBusy(false);
    }
  }

  async function activateSelected() {
    if (!selectedProgram) return;
    setBusy(true);
    try {
      const r = await api.activate(selectedProgram.id);
      log('info', `已激活 ${r.active}（上一版 ${r.previous || '无'}）`);
      await refreshPrograms();
    } catch (e) {
      log('error', `激活失败：${(e as Error).message}`);
    } finally {
      setBusy(false);
    }
  }

  async function rollback() {
    setBusy(true);
    try {
      const r = await api.rollback();
      log('warn', `已回滚到 ${r.active}`);
      await refreshPrograms();
    } catch (e) {
      log('error', `回滚失败：${(e as Error).message}`);
    } finally {
      setBusy(false);
    }
  }

  async function saveBindings() {
    if (!selectedProgram) return;
    setBusy(true);
    try {
      const p = await api.setBindings(selectedProgram.id, inputs, outputs);
      setSelectedProgram(p);
      log('info', `绑定已保存：${p.id}`);
      await refreshPrograms();
    } catch (e) {
      log('error', `绑定失败：${(e as Error).message}`);
    } finally {
      setBusy(false);
    }
  }

  useEffect(() => {
    if (selectedProgram) {
      setInputs(Array.from({ length: selectedProgram.inputCount }, (_, i) => selectedProgram.bindings?.inputs?.[i] ?? ''));
      setOutputs(Array.from({ length: selectedProgram.outputCount }, (_, i) => selectedProgram.bindings?.outputs?.[i] ?? ''));
    }
  }, [selectedProgram]);

  const statusText = useMemo(() => (sync ? (sync.inSync ? '已同步' : '存在漂移') : '未连接'), [sync]);

  if (platformMode) return <PlatformWorkspace onBack={() => setPlatformMode(false)} />;

  return (
    <div className="shell">
      <header className="menubar">
        <div className="brand">Nexus DCS 工程站</div>
        <nav className="menu">
          <button onClick={newProject}>新建</button>
          <button onClick={openProject}>打开</button>
          <button onClick={downloadProject}>保存</button>
          <button onClick={() => setPlatformMode(true)}>平台模式</button>
        </nav>
        <div className="onlinebar">
          <span className={`dot ${online ? 'on' : ''}`} />
          <b>{online ? '在线' : '离线'}</b>
          <span className="muted">· {statusText} · active={sync?.controller.active || '无'}</span>
          <span className="muted">· {username}（{role}）</span>
          <button className="btn" onClick={() => { clear(); api.setToken(''); }}>退出</button>
        </div>
      </header>

      <div className="commandbar">
        <button className="btn" onClick={refreshPrograms}>刷新</button>
        <span className="sep" />
        <button className="btn" title="撤销 (Ctrl+Z)" onClick={undo}>↶</button>
        <button className="btn" title="重做 (Ctrl+Y)" onClick={redo}>↷</button>
        <span className="sep" />
        <button className="btn" onClick={compileOnly} disabled={compiling || !activeBlock}>编译</button>
        <button className="btn primary" onClick={downloadCurrent} disabled={compiling || busy || !activeBlock}>下载到控制器</button>
        <button className="btn" onClick={rollback} disabled={busy}>回滚</button>
        <span className="sep" />
        <button className="btn" onClick={() => setOnline((v) => !v)}>{online ? '切换到离线' : '切换到在线'}</button>
        <span className="spacer" />
        <span className="muted">{base}</span>
      </div>

      <main className="main">
        <ProjectTree
          project={project}
          activeBlockId={activeId}
          managerPrograms={managerPrograms}
          selectedProgram={selectedProgram}
          onOpenBlock={openBlock}
          onAddBlock={addBlock}
          onRenameBlock={renameBlock}
          onDeleteBlock={deleteBlock}
          onSelectProgram={setSelectedProgram}
          onUpload={uploadFile}
        />

        <section className="editor-area">
          <div className="tabs">
            {openIds.map((id) => {
              const b = project.blocks.find((x) => x.id === id);
              if (!b) return null;
              return (
                <button key={id} className={activeId === id ? 'on' : ''} onClick={() => setActiveId(id)}>
                  {b.name} [{b.language.toUpperCase()}]
                  <span className="tab-x" onClick={(e) => { e.stopPropagation(); closeTab(id); }}>×</span>
                </button>
              );
            })}
            <span className="spacer" />
            {activeBlock && <span className="muted">{activeBlock.name} · {activeBlock.language.toUpperCase()}</span>}
          </div>

          <div className="editor-body">
            {activeBlock?.language === 'st' && (
              <StEditor value={activeBlock.source} errorLine={errorLine}
                        onChange={(v) => updateBlock(activeBlock.id, { source: v })} />
            )}
            {activeBlock?.language === 'fbd' && (
              <FbdEditor
                key={activeBlock.id}
                value={activeBlock.fbd ?? blankFbd(activeBlock.name)}
                busy={busy}
                onChange={(doc) => updateBlock(activeBlock.id, { fbd: doc })}
                onGenerate={(doc) => {
                  api.compileFbd(doc).then((r) => {
                    updateBlock(activeBlock.id, { source: r.st });
                    log('info', 'FBD 已生成 ST（保存在程序块源码中）');
                  }).catch((e) => log('error', `FBD 转换失败：${(e as Error).message}`));
                }}
                onDownload={downloadFbdDoc}
              />
            )}
            {!activeBlock && <div className="empty">在项目树中打开或新建程序块</div>}
          </div>

          <BottomPanel tab={bottomTab} onTab={setBottomTab} messages={messages} io={io} />
        </section>

        <Inspector
          program={selectedProgram}
          inputs={inputs}
          outputs={outputs}
          onInput={(i, v) => setInputs((arr) => arr.map((x, j) => (j === i ? v : x)))}
          onOutput={(i, v) => setOutputs((arr) => arr.map((x, j) => (j === i ? v : x)))}
          onSaveBindings={saveBindings}
          onActivate={activateSelected}
        />
      </main>
    </div>
  );
}
