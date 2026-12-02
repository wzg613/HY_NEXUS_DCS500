import { useEffect, useState } from 'react';
import { PlatformApi } from '../services/platform';

const api = new PlatformApi();

interface Diag { version: string; uptimeSec: number; devices: number; points: number; values: number; scanMs: number; lastScan: string; controller: string; modbus: string; license: string; }

export default function DiagnosticsDialog(props: { onClose: () => void }) {
  const [d, setD] = useState<Diag | null>(null);
  const [error, setError] = useState('');

  async function load() { try { setD(await api.diagnostics()); } catch (e) { setError((e as Error).message); } }
  useEffect(() => { load(); const t = setInterval(load, 3000); return () => clearInterval(t); }, []);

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
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
