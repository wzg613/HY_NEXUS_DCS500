import { useState } from 'react';
import { PlatformApi, PlatformProject } from '../services/platform';

const api = new PlatformApi();

interface Hit { kind: string; id?: string; name: string; type?: string; pouId?: string; pouName?: string; line?: number; text?: string; }

export default function SearchDialog(props: {
  project: PlatformProject;
  onOpen: (pouId: string, line: number) => void;
  onChanged: () => void;
  onClose: () => void;
}) {
  const [q, setQ] = useState('');
  const [hits, setHits] = useState<Hit[]>([]);
  const [error, setError] = useState('');

  async function run() {
    if (!q.trim()) return;
    try { setHits((await api.search(props.project.id, q.trim())).hits ?? []); setError(''); }
    catch (e) { setError((e as Error).message); }
  }

  async function rename(h: Hit) {
    if (!h.id) return;
    const nn = window.prompt(`重命名 ${h.name} 为`, h.name);
    if (!nn || nn === h.name) return;
    try { await api.renameSymbol(props.project.id, h.kind, h.id, nn); props.onChanged(); await run(); }
    catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 640 }}>
        <div className="modal-title">符号搜索 · {props.project.name}</div>
        {error && <div className="error">{error}</div>}
        <div className="pane-actions">
          <input className="input" style={{ flex: 1 }} placeholder="变量 / POU / 标签 / 代码" value={q}
                 onChange={(e) => setQ(e.target.value)} onKeyDown={(e) => { if (e.key === 'Enter') void run(); }} />
          <button className="btn primary" onClick={run}>搜索</button>
        </div>
        <table className="table">
          <thead><tr><th>类型</th><th>名称</th><th>位置</th><th /></tr></thead>
          <tbody>
            {hits.map((h, i) => (
              <tr key={i}>
                <td>{h.kind}</td>
                <td>{h.name}{h.type ? ` : ${h.type}` : ''}</td>
                <td>{h.pouName ? `${h.pouName}${h.line ? `:${h.line}` : ''}` : '-'}</td>
                <td>
                  {h.pouId && <button className="mini" onClick={() => props.onOpen(h.pouId!, h.line ?? 1)}>打开</button>}
                  {(h.kind === 'pou' || h.kind === 'tag' || h.kind === 'variable') && <button className="mini" onClick={() => rename(h)}>重命名</button>}
                </td>
              </tr>
            ))}
            {hits.length === 0 && <tr><td colSpan={4} className="empty">无结果</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
