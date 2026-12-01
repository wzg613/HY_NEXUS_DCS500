import { useEffect, useState } from 'react';
import { PlatformApi, PlatformProject } from '../services/platform';

const api = new PlatformApi();

interface Lib { id: string; name: string; version: string; content: string; dependencies?: string[]; visibility?: string; }

export default function LibraryDialog(props: { project: PlatformProject; onClose: () => void }) {
  const [libs, setLibs] = useState<Lib[]>([]);
  const [error, setError] = useState('');

  async function load() {
    try { const r = await api.listLibraries(props.project.id); setLibs(r.libraries ?? []); }
    catch (e) { setError((e as Error).message); }
  }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.project.id]);

  async function add() {
    const name = window.prompt('库名称', 'MyLib');
    if (!name) return;
    const version = window.prompt('版本', '1.0.0') || '1.0.0';
    const content = window.prompt('内容（可选）', '') || '';
    const deps = window.prompt('依赖（逗号分隔，如 LibA@1.0.0）', '') || '';
    const visibility = window.prompt('可见性 PUBLIC / PRIVATE', 'PUBLIC') || 'PUBLIC';
    const dependencies = deps.split(',').map((x) => x.trim()).filter(Boolean);
    try { await api.createLibrary(props.project.id, { name, version, content, dependencies, visibility }); await load(); }
    catch (e) { setError((e as Error).message); }
  }

  async function remove(l: Lib) {
    try { await api.deleteLibrary(l.id); await load(); }
    catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 480 }}>
        <div className="modal-title">库 · {props.project.name}</div>
        <div className="modal-actions" style={{ justifyContent: 'flex-start' }}>
          <button className="btn primary" onClick={add}>新增库</button>
          <span className="spacer" />
          <button className="btn" onClick={props.onClose}>关闭</button>
        </div>
        {error && <div className="error">{error}</div>}
        <table className="table">
          <thead><tr><th>名称</th><th>版本</th><th>可见性</th><th>依赖</th><th></th></tr></thead>
          <tbody>
            {libs.map((l) => (
              <tr key={l.id}><td>{l.name}</td><td>{l.version}</td><td>{l.visibility ?? 'PUBLIC'}</td><td>{(l.dependencies ?? []).join(', ')}</td>
                <td><button className="mini" onClick={() => remove(l)}>×</button></td></tr>
            ))}
            {libs.length === 0 && <tr><td colSpan={5} className="empty">暂无库</td></tr>}
          </tbody>
        </table>
      </div>
    </div>
  );
}
