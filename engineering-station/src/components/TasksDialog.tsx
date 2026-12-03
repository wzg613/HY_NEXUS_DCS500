import { useEffect, useState } from 'react';
import { PlatformApi, PlatformPou, PlatformProject, PlatformTask } from '../services/platform';

const api = new PlatformApi();

export default function TasksDialog(props: { project: PlatformProject; pous: PlatformPou[]; onClose: () => void; onChanged: () => void }) {
  const [tasks, setTasks] = useState<PlatformTask[]>([]);
  const [error, setError] = useState('');
  const [status, setStatus] = useState<Record<string, { executions: number; overruns: number; paused: boolean; fault: boolean }>>({});
  const [lineMap, setLineMap] = useState<Record<string, number[]>>({});

  async function load() { try { setTasks((await api.listTasks(props.project.id)).tasks ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => {
    load();
    let stop = false;
    async function tick() {
      try {
        const r = await api.taskStatus();
        if (stop) return;
        const m: Record<string, { executions: number; overruns: number; paused: boolean; fault: boolean }> = {};
        for (const t of r.tasks ?? []) m[t.id] = { executions: t.executions, overruns: t.overruns, paused: t.paused, fault: t.fault };
        setStatus(m);
      } catch { /* 控制器未就绪 */ }
    }
    tick();
    const timer = setInterval(tick, 2000);
    return () => { stop = true; clearInterval(timer); };
  }, [props.project.id]);

  async function add() {
    const name = window.prompt('任务名称', `Task_${tasks.length + 1}`);
    if (!name) return;
    try {
      await api.createTask(props.project.id, { name, kind: 'cyclic', intervalMs: 100, priority: 1, enabled: true });
      await load(); props.onChanged();
    } catch (e) { setError((e as Error).message); }
  }

  function patch(id: string, p: Partial<PlatformTask>) {
    setTasks((list) => list.map((t) => (t.id === id ? { ...t, ...p } : t)));
  }

  async function save(t: PlatformTask) {
    try { await api.updateTask(t); await load(); props.onChanged(); }
    catch (e) { setError((e as Error).message); }
  }

  async function remove(t: PlatformTask) {
    try { await api.deleteTask(t.id); await load(); props.onChanged(); }
    catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 720 }}>
        <div className="modal-title">任务配置 · {props.project.name}</div>
        {error && <div className="error">{error}</div>}
        <div className="pane-actions"><button className="btn primary" onClick={add}>+ 任务</button></div>
        <table className="table">
          <thead><tr><th>名称</th><th>类型</th><th>周期 ms</th><th>优先级</th><th>程序</th><th>启用</th><th>状态</th><th /></tr></thead>
          <tbody>
            {tasks.map((t) => (
              <tr key={t.id}>
                <td><input className="input" value={t.name} onChange={(e) => patch(t.id, { name: e.target.value })} /></td>
                <td>
                  <select className="input" value={t.kind} onChange={(e) => patch(t.id, { kind: e.target.value })}>
                    <option value="cyclic">cyclic</option><option value="event">event</option>
                  </select>
                </td>
                <td><input className="input" value={t.intervalMs} onChange={(e) => patch(t.id, { intervalMs: Number(e.target.value) || 0 })} /></td>
                <td><input className="input" value={t.priority} onChange={(e) => patch(t.id, { priority: Number(e.target.value) || 1 })} /></td>
                <td>
                  <select className="input" value={t.programId ?? ''} onChange={(e) => patch(t.id, { programId: e.target.value })}>
                    <option value="">—</option>
                    {props.pous.filter((p) => p.kind === 'PROGRAM').map((p) => <option key={p.id} value={p.id}>{p.name}</option>)}
                  </select>
                </td>
                <td><input type="checkbox" checked={t.enabled} onChange={(e) => patch(t.id, { enabled: e.target.checked })} /></td>
                <td className="muted">{status[t.id] ? `执行 ${status[t.id].executions} / 超时 ${status[t.id].overruns}${status[t.id].paused ? ' / 暂停' : ''}${status[t.id].fault ? ' / 故障' : ''}` : '-'}</td>
                <td>
                  <button className="mini" title="下载到任务" onClick={async () => { try { const r = await api.downloadTask(props.project.id, t.id); setLineMap((m) => ({ ...m, [t.id]: r.lines ?? [] })); await save(t); } catch (e) { setError((e as Error).message); } }}>下载</button>
                  <button className="mini" title="暂停任务" onClick={async () => { try { await api.taskDebugAction(t.id, 'pause'); } catch (e) { setError((e as Error).message); } }}>暂停</button>
                  <button className="mini" title="继续任务" onClick={async () => { try { await api.taskDebugAction(t.id, 'resume'); } catch (e) { setError((e as Error).message); } }}>继续</button>
                  <button className="mini" title="单步任务" onClick={async () => { try { await api.taskDebugAction(t.id, 'step'); } catch (e) { setError((e as Error).message); } }}>单步</button>
                  {status[t.id]?.fault && <button className="mini" title="复位故障" onClick={async () => { try { await api.taskReset(t.id); } catch (e) { setError((e as Error).message); } }}>复位</button>}
                  <button className="mini" title="按源码行设断点" onClick={async () => {
                    const line = Number(window.prompt('断点源码行', ''));
                    if (!Number.isFinite(line)) return;
                    const pc = (lineMap[t.id] ?? []).indexOf(line);
                    if (pc < 0) { setError(`任务 ${t.name} 没有第 ${line} 行对应的指令，请先下载`); return; }
                    try { await api.taskBreakpoint(t.id, pc, true); } catch (e) { setError((e as Error).message); }
                  }}>断点</button>
                  <button className="mini" title="保存" onClick={() => save(t)}>✓</button>
                  <button className="mini" title="删除" onClick={() => remove(t)}>×</button>
                </td>
              </tr>
            ))}
            {tasks.length === 0 && <tr><td colSpan={8} className="empty">暂无任务</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
