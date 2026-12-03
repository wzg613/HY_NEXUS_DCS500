import { useEffect, useState } from 'react';
import { DeviceModule, PlatformApi, PlatformDevice } from '../services/platform';

const api = new PlatformApi();

export default function HardwareDialog(props: { device: PlatformDevice; onClose: () => void }) {
  const [modules, setModules] = useState<DeviceModule[]>([]);
  const [error, setError] = useState('');
  const [templates, setTemplates] = useState<Record<string, Record<string, string>>>({});

  async function load() { try { setModules((await api.listModules(props.device.id)).modules ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => {
    load();
    api.moduleTemplates().then((r) => setTemplates(r.templates ?? {})).catch(() => undefined);
    /* eslint-disable-next-line */
  }, [props.device.id]);

  async function add() {
    const name = window.prompt('模块名称', 'DI16');
    if (!name) return;
    const type = window.prompt('模块类型（CPU/DI16/DO16/AI8/AO8/COMM）', 'DI16') || 'DI16';
    const slot = Number(window.prompt('插槽号', String(modules.length + 1)) || modules.length + 1);
    try { await api.createModule(props.device.id, { name, type, slot, params: '{}' }); await load(); }
    catch (e) { setError((e as Error).message); }
  }

  async function edit(m: DeviceModule) {
    const text = window.prompt('参数 JSON（如 {"range":"24V"}）', m.params || '{}');
    if (text === null) return;
    let parsed = '{}';
    try { parsed = JSON.stringify(JSON.parse(text)); } catch { setError('参数不是合法 JSON'); return; }
    try { await api.updateModule(m.id, { ...m, params: parsed }); await load(); setError(''); }
    catch (e) { setError((e as Error).message); }
  }

  async function remove(m: DeviceModule) {
    try { await api.deleteModule(m.id); await load(); } catch (e) { setError((e as Error).message); }
  }

  async function exportConfig() {
    try {
      const data = await api.hardwareConfig(props.device.projectId);
      const blob = new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' });
      const a = document.createElement('a');
      a.href = URL.createObjectURL(blob);
      a.download = `${props.device.projectId}-hardware.json`;
      a.click();
      URL.revokeObjectURL(a.href);
    } catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 520 }}>
        <div className="modal-title">机架 / 模块 · {props.device.name}</div>
        {error && <div className="error">{error}</div>}
        <div className="pane-actions">
          <button className="btn primary" onClick={add}>+ 模块</button>
          <button className="btn" onClick={exportConfig}>导出硬件配置</button>
        </div>
        {Object.keys(templates).length > 0 && (
          <div className="muted" style={{ padding: '0 8px 6px', fontSize: 11 }}>
            参数模板：{Object.entries(templates).map(([t, p]) => `${t}(${Object.keys(p).join('/')})`).join('  ')}
          </div>
        )}
        <table className="table">
          <thead><tr><th>插槽</th><th>名称</th><th>类型</th><th>参数</th><th /></tr></thead>
          <tbody>
            {modules.map((m) => (
              <tr key={m.id}><td>{m.slot}</td><td>{m.name}</td><td>{m.type}</td>
                <td className="muted" title={m.params}>{m.params}</td>
                <td><button className="mini" onClick={() => edit(m)}>编辑</button>
                    <button className="mini" onClick={() => remove(m)}>×</button></td></tr>
            ))}
            {modules.length === 0 && <tr><td colSpan={5} className="empty">暂无模块</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
