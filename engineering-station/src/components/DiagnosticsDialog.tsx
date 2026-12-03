import { useEffect, useState } from 'react';
import { PlatformApi } from '../services/platform';

const api = new PlatformApi();

interface Diag { version: string; uptimeSec: number; devices: number; points: number; values: number; scanMs: number; lastScan: string; controller: string; modbus: string; license: string; }

export default function DiagnosticsDialog(props: { onClose: () => void; projectId?: string }) {
  const [d, setD] = useState<Diag | null>(null);
  const [error, setError] = useState('');
  const [events, setEvents] = useState<{ id: string; ts: string; kind: string; severity: string; message: string }[]>([]);

  async function load() { try { setD(await api.diagnostics()); } catch (e) { setError((e as Error).message); } }
  useEffect(() => {
    load();
    if (props.projectId) api.events(props.projectId).then((r) => setEvents(r.events ?? [])).catch(() => undefined);
    const t = setInterval(load, 3000);
    return () => clearInterval(t);
  }, [props.projectId]);

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 520 }}>
        <div className="modal-title">运行诊断</div>
        {error && <div className="error">{error}</div>}
        {d && (
          <table className="table">
            <tbody>
              <tr><th>版本</th><td>{d.version}</td></tr>
              <tr><th>运行时长</th><td>{Math.floor(d.uptimeSec / 60)} 分钟</td></tr>
              <tr><th>采集设备/点/有效值</th><td>{d.devices} / {d.points} / {d.values}</td></tr>
              <tr><th>扫描耗时</th><td>{d.scanMs} ms</td></tr>
              <tr><th>最近扫描</th><td>{d.lastScan || '-'}</td></tr>
              <tr><th>控制器</th><td>{d.controller || '-'}</td></tr>
              <tr><th>Modbus</th><td>{d.modbus || '-'}</td></tr>
              <tr><th>许可</th><td>{d.license}</td></tr>
            </tbody>
          </table>
        )}
        {events.length > 0 && (
          <>
            <div className="modal-title" style={{ marginTop: 8 }}>事件缓冲</div>
            <div style={{ maxHeight: 220, overflow: 'auto' }}>
              <table className="table">
                <thead><tr><th>时间</th><th>类型</th><th>级别</th><th>消息</th></tr></thead>
                <tbody>
                  {events.map((e) => (
                    <tr key={e.id}><td>{e.ts.replace('T', ' ').slice(0, 19)}</td><td>{e.kind}</td>
                      <td className={e.severity === 'error' ? 'err' : ''}>{e.severity}</td><td>{e.message}</td></tr>
                  ))}
                </tbody>
              </table>
            </div>
          </>
        )}
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
