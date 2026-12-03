import { useEffect, useState } from 'react';
import { PlatformApi, PlatformPou, PlatformProject, PlatformTask } from '../services/platform';

const api = new PlatformApi();

export default function TasksDialog(props: { project: PlatformProject; pous: PlatformPou[]; onClose: () => void; onChanged: () => void }) {
  const [tasks, setTasks] = useState<PlatformTask[]>([]);
  const [error, setError] = useState('');

  async function load() { try { setTasks((await api.listTasks(props.project.id)).tasks ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.project.id]);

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
          <thead><tr><th>名称</th><th>类型</th><th>周期 ms</th><th>优先级</th><th>程序</th><th>启用</th><th /></tr></thead>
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
                <td>
                  <button className="mini" title="保存" onClick={() => save(t)}>✓</button>
                  <button className="mini" title="删除" onClick={() => remove(t)}>×</button>
                </td>
              </tr>
            ))}
            {tasks.length === 0 && <tr><td colSpan={7} className="empty">暂无任务</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
