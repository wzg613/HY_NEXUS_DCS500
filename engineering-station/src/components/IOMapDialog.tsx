import { useEffect, useState } from 'react';
import { IOMapEntry, PlatformApi, PlatformDevice, PlatformProject, PlatformTag } from '../services/platform';

const api = new PlatformApi();

export default function IOMapDialog(props: { project: PlatformProject; onClose: () => void }) {
  const [entries, setEntries] = useState<IOMapEntry[]>([]);
  const [devices, setDevices] = useState<PlatformDevice[]>([]);
  const [points, setPoints] = useState<{ id: string; name: string; deviceId: string; type: string }[]>([]);
  const [error, setError] = useState('');

  async function load() {
    try {
      setEntries((await api.ioMap(props.project.id)).entries ?? []);
      const ds = (await api.listDevices(props.project.id)).devices ?? [];
      setDevices(ds);
      const pts: { id: string; name: string; deviceId: string; type: string }[] = [];
      for (const d of ds) {
        const r = await api.listPoints(d.id);
        for (const p of r.points ?? []) pts.push({ id: p.id, name: p.name, deviceId: d.id, type: p.type });
      }
      setPoints(pts);
    } catch (e) { setError((e as Error).message); }
  }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.project.id]);

  async function save(e: IOMapEntry, binding: string) {
    const tags = (await api.listTags(props.project.id)).tags ?? [];
    const t = tags.find((x) => x.id === e.tagId);
    if (!t) return;
    try {
      await api.updateTag({ ...t, binding } as PlatformTag);
      await load();
    } catch (err) { setError((err as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 760 }}>
        <div className="modal-title">IO 映射 · {props.project.name}</div>
        {error && <div className="error">{error}</div>}
        <table className="table">
          <thead><tr><th>标签</th><th>类型</th><th>地址</th><th>设备点</th><th>状态</th></tr></thead>
          <tbody>
            {entries.map((e) => (
              <tr key={e.tagId}>
                <td>{e.tagName}</td>
                <td>{e.type}</td>
                <td><input className="input" value={e.address ?? ''} readOnly /></td>
                <td>
                  <select className="input" value={e.binding ?? ''} onChange={(ev) => void save(e, ev.target.value)}>
                    <option value="">—</option>
                    {points.map((p) => {
                      const d = devices.find((x) => x.id === p.deviceId);
                      return <option key={p.id} value={`dev:${p.deviceId}:${p.id}`}>{d?.name}.{p.name} ({p.type})</option>;
                    })}
                  </select>
                </td>
                <td>{e.binding ? (e.deviceName && e.pointName ? `${e.deviceName}.${e.pointName}` : '绑定无效') : '未映射'}</td>
              </tr>
            ))}
            {entries.length === 0 && <tr><td colSpan={5} className="empty">暂无全局标签</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions">
          <button className="btn" onClick={load}>刷新</button>
          <span className="spacer" />
          <button className="btn" onClick={props.onClose}>关闭</button>
        </div>
      </div>
    </div>
  );
}
