import { useEffect, useState } from 'react';
import { DeviceModule, PlatformApi, PlatformDevice } from '../services/platform';

const api = new PlatformApi();

export default function HardwareDialog(props: { device: PlatformDevice; onClose: () => void }) {
  const [modules, setModules] = useState<DeviceModule[]>([]);
  const [error, setError] = useState('');

  async function load() { try { setModules((await api.listModules(props.device.id)).modules ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.device.id]);

  async function add() {
    const name = window.prompt('模块名称', 'DI16');
    if (!name) return;
    const type = window.prompt('模块类型（CPU/DI16/DO16/AI8/AO8/COMM）', 'DI16') || 'DI16';
    const slot = Number(window.prompt('插槽号', String(modules.length + 1)) || modules.length + 1);
    try { await api.createModule(props.device.id, { name, type, slot, params: '{}' }); await load(); }
    catch (e) { setError((e as Error).message); }
  }

  async function remove(m: DeviceModule) {
    try { await api.deleteModule(m.id); await load(); } catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 520 }}>
        <div className="modal-title">机架 / 模块 · {props.device.name}</div>
        {error && <div className="error">{error}</div>}
        <div className="pane-actions"><button className="btn primary" onClick={add}>+ 模块</button></div>
        <table className="table">
          <thead><tr><th>插槽</th><th>名称</th><th>类型</th><th /></tr></thead>
          <tbody>
            {modules.map((m) => (
              <tr key={m.id}><td>{m.slot}</td><td>{m.name}</td><td>{m.type}</td>
                <td><button className="mini" onClick={() => remove(m)}>×</button></td></tr>
            ))}
            {modules.length === 0 && <tr><td colSpan={4} className="empty">暂无模块</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
