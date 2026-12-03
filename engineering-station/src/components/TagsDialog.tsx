import { useEffect, useState } from 'react';
import { PlatformApi, PlatformProject, PlatformTag } from '../services/platform';

const api = new PlatformApi();

export default function TagsDialog(props: { project: PlatformProject; onClose: () => void; onChanged: () => void }) {
  const [tags, setTags] = useState<PlatformTag[]>([]);
  const [error, setError] = useState('');

  async function load() { try { setTags((await api.listTags(props.project.id)).tags ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.project.id]);

  async function add() {
    const name = window.prompt('标签名称', `Tag_${tags.length + 1}`);
    if (!name) return;
    try {
      await api.createTag(props.project.id, { name, type: 'BOOL', address: '', binding: '', readonly: false, retain: false });
      await load(); props.onChanged();
    } catch (e) { setError((e as Error).message); }
  }

  function patch(id: string, p: Partial<PlatformTag>) {
    setTags((list) => list.map((t) => (t.id === id ? { ...t, ...p } : t)));
  }

  async function save(t: PlatformTag) {
    try { await api.updateTag(t); await load(); props.onChanged(); }
    catch (e) { setError((e as Error).message); }
  }

  async function remove(t: PlatformTag) {
    try { await api.deleteTag(t.id); await load(); props.onChanged(); }
    catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 820 }}>
        <div className="modal-title">全局标签 · {props.project.name}</div>
        {error && <div className="error">{error}</div>}
        <div className="pane-actions"><button className="btn primary" onClick={add}>+ 标签</button></div>
        <table className="table">
          <thead><tr><th>名称</th><th>类型</th><th>地址</th><th>绑定设备点</th><th>注释</th><th>只读</th><th>保持</th><th /></tr></thead>
          <tbody>
            {tags.map((t) => (
              <tr key={t.id}>
                <td><input className="input" value={t.name} onChange={(e) => patch(t.id, { name: e.target.value })} /></td>
                <td>
                  <select className="input" value={t.type} onChange={(e) => patch(t.id, { type: e.target.value })}>
                    {['BOOL', 'INT', 'DINT', 'REAL', 'LREAL', 'TIME', 'STRING'].map((x) => <option key={x}>{x}</option>)}
                  </select>
                </td>
                <td><input className="input" placeholder="%IX0.0" value={t.address ?? ''} onChange={(e) => patch(t.id, { address: e.target.value })} /></td>
                <td><input className="input" placeholder="dev:<id>:<point>" value={t.binding ?? ''} onChange={(e) => patch(t.id, { binding: e.target.value })} /></td>
                <td><input className="input" value={t.comment ?? ''} onChange={(e) => patch(t.id, { comment: e.target.value })} /></td>
                <td><input type="checkbox" checked={t.readonly} onChange={(e) => patch(t.id, { readonly: e.target.checked })} /></td>
                <td><input type="checkbox" checked={t.retain} onChange={(e) => patch(t.id, { retain: e.target.checked })} /></td>
                <td>
                  <button className="mini" title="保存" onClick={() => save(t)}>✓</button>
                  <button className="mini" title="删除" onClick={() => remove(t)}>×</button>
                </td>
              </tr>
            ))}
            {tags.length === 0 && <tr><td colSpan={8} className="empty">暂无全局标签</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
