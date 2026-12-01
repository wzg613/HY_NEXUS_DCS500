import { useEffect, useState } from 'react';
import { PlatformApi, PlatformProject } from '../services/platform';

const api = new PlatformApi();

interface Version { id: string; name: string; createdAt: string; }

export default function VersionsDialog(props: {
  project: PlatformProject;
  onClose: () => void;
  onRestored: (p: PlatformProject) => void;
}) {
  const [versions, setVersions] = useState<Version[]>([]);
  const [error, setError] = useState('');

  async function load() {
    try { const r = await api.listVersions(props.project.id); setVersions(r.versions ?? []); }
    catch (e) { setError((e as Error).message); }
  }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.project.id]);

  async function save() {
    const name = window.prompt('版本名称', new Date().toLocaleString());
    if (!name) return;
    try { await api.saveVersion(props.project.id, name); await load(); }
    catch (e) { setError((e as Error).message); }
  }

  async function compare(v: Version) {
    try {
      const d = await api.diffVersion(props.project.id, v.id);
      window.alert(`新增: ${d.added.join(', ') || '无'}\n删除: ${d.removed.join(', ') || '无'}\n修改: ${d.changed.join(', ') || '无'}`);
    } catch (e) { setError((e as Error).message); }
  }

  async function restore(v: Version) {
    if (!window.confirm(`恢复版本 ${v.name}？将覆盖当前项目内容。`)) return;
    try { const p = await api.restoreVersion(props.project.id, v.id); props.onRestored(p); }
    catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 520 }}>
        <div className="modal-title">版本 · {props.project.name}</div>
        <div className="modal-actions" style={{ justifyContent: 'flex-start' }}>
          <button className="btn primary" onClick={save}>保存当前版本</button>
          <span className="spacer" />
          <button className="btn" onClick={props.onClose}>关闭</button>
        </div>
        {error && <div className="error">{error}</div>}
        <table className="table">
          <thead><tr><th>名称</th><th>时间</th><th></th></tr></thead>
          <tbody>
            {versions.map((v) => (
              <tr key={v.id}>
                <td>{v.name}</td><td>{v.createdAt}</td>
                <td>
                  <button className="btn" onClick={() => compare(v)}>比较</button>
                  <button className="btn" onClick={() => restore(v)}>恢复</button>
                </td>
              </tr>
            ))}
            {versions.length === 0 && <tr><td colSpan={3} className="empty">暂无版本</td></tr>}
          </tbody>
        </table>
      </div>
    </div>
  );
}
