import { useEffect, useState } from 'react';
import { DeviceModule, DevicePoint, PlatformApi, PlatformDevice } from '../services/platform';
import HistoryDialog from './HistoryDialog';

const api = new PlatformApi();

export default function DevicePointsDialog(props: { device: PlatformDevice; onClose: () => void }) {
  const [points, setPoints] = useState<DevicePoint[]>([]);
  const [name, setName] = useState('temp');
  const [fn, setFn] = useState('holding');
  const [address, setAddress] = useState('0');
  const [type, setType] = useState('float32');
  const [scale, setScale] = useState('1');
  const [unit, setUnit] = useState('');
  const [byteOrder, setByteOrder] = useState('');
  const [wordOrder, setWordOrder] = useState('');
  const [writeVals, setWriteVals] = useState<Record<string, string>>({});
  const [writeMsg, setWriteMsg] = useState('');
  const [test, setTest] = useState('');
  const [error, setError] = useState('');
  const [historyPoint, setHistoryPoint] = useState<DevicePoint | null>(null);
  const [values, setValues] = useState<Record<string, { value: number; ok: boolean; forced?: boolean; error?: string }>>({});
  const [modules, setModules] = useState<DeviceModule[]>([]);
  const [moduleId, setModuleId] = useState('');

  async function load() {
    try {
      const r = await api.listPoints(props.device.id); setPoints(r.points ?? []);
      const m = await api.listModules(props.device.id); setModules(m.modules ?? []);
    } catch (e) { setError((e as Error).message); }
  }
  useEffect(() => {
    setByteOrder('');
    setWordOrder('');
    load(); /* eslint-disable-next-line */
  }, [props.device.id]);

  useEffect(() => {
    let stop = false;
    async function tick() {
      try {
        const r = await api.deviceValues(props.device.id);
        if (stop) return;
        const map: Record<string, { value: number; ok: boolean; forced?: boolean; error?: string }> = {};
        for (const p of r.points ?? []) map[p.id] = { value: p.value, ok: p.ok, forced: p.forced, error: p.error };
        setValues(map);
      } catch { /* 静默 */ }
    }
    tick();
    const t = setInterval(tick, 1500);
    return () => { stop = true; clearInterval(t); };
  }, [props.device.id]);

  async function add() {
    try {
      const p = await api.createPoint(props.device.id, {
        name, function: fn, address: Number(address) || 0, type, scale: Number(scale) || 1, unit, byteOrder, wordOrder, moduleId,
      });
      setPoints((list) => [...list, p]);
      setError('');
    } catch (e) { setError((e as Error).message); }
  }

  async function remove(p: DevicePoint) {
    try { await api.deletePoint(p.id); setPoints((list) => list.filter((x) => x.id !== p.id)); }
    catch (e) { setError((e as Error).message); }
  }

  async function force(p: DevicePoint) {
    const v = Number(writeVals[p.id]);
    if (!Number.isFinite(v)) { setWriteMsg('强制值无效'); return; }
    try {
      const r = await api.forcePoint(props.device.id, p.id, v);
      setWriteMsg(r.ok ? `已强制 ${p.name}=${v}` : '强制失败');
    } catch (e) { setWriteMsg(`强制失败：${(e as Error).message}`); }
  }

  async function unforce(p: DevicePoint) {
    try {
      await api.unforcePoint(props.device.id, p.id);
      setWriteMsg(`已取消强制 ${p.name}`);
    } catch (e) { setWriteMsg(`取消失败：${(e as Error).message}`); }
  }

  async function writePoint(p: DevicePoint) {
    const v = Number(writeVals[p.id]);
    if (!Number.isFinite(v)) { setWriteMsg('写值无效'); return; }
    try {
      const r = await api.writePoint(props.device.id, p.id, v);
      setWriteMsg(r.ok ? `写入成功 ${p.name}=${v}` : `写入失败：${r.error}`);
    } catch (e) { setWriteMsg(`写入失败：${(e as Error).message}`); }
  }

  async function runTest() {
    try {
      const r = await api.testDevice(props.device.id);
      setTest(r.ok ? `连接成功，寄存器0=${r.value}，${r.ms} ms` : `连接失败：${r.error}（${r.ms} ms）`);
    } catch (e) { setTest(`连接失败：${(e as Error).message}`); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 640 }}>
        <div className="modal-title">点表 · {props.device.name}（{props.device.address}）</div>
        <div className="modal-actions" style={{ justifyContent: 'flex-start' }}>
          <button className="btn" onClick={runTest}>测试连接</button>
          {test && <span className="muted">{test}</span>}
          {writeMsg && <span className="muted">{writeMsg}</span>}
          <span className="spacer" />
          <button className="btn" onClick={props.onClose}>关闭</button>
        </div>
        {error && <div className="error">{error}</div>}
        <table className="table">
          <thead><tr><th>名称</th><th>功能</th><th>地址</th><th>类型</th><th>字节/字序</th><th>模块</th><th>值</th><th>写值</th><th></th></tr></thead>
          <tbody>
            {points.map((p) => (
              <tr key={p.id}>
                <td>{p.name}</td><td>{p.function}</td><td>{p.address}</td>
                <td>{p.type}</td><td>{p.byteOrder ?? 'AB'}/{p.wordOrder ?? 'AB'}</td>
                <td>
                  <select className="input" value={p.moduleId ?? ''} onChange={async (e) => {
                    const mid = e.target.value;
                    try { await api.updatePoint(p.id, { ...p, moduleId: mid }); setPoints((l) => l.map((x) => x.id === p.id ? { ...x, moduleId: mid } : x)); }
                    catch (err) { setError((err as Error).message); }
                  }}>
                    <option value="">—</option>
                    {modules.map((m) => <option key={m.id} value={m.id}>{m.name}</option>)}
                  </select>
                </td>
                <td>{values[p.id]?.ok ? values[p.id].value.toFixed(3) : (values[p.id]?.error ?? '-')}</td>
                <td>
                  <input className="input" style={{ width: 60 }} value={writeVals[p.id] ?? ''}
                         onChange={(e) => setWriteVals((m) => ({ ...m, [p.id]: e.target.value }))} />
                  <button className="mini" onClick={() => writePoint(p)}>写</button>
                  <button className="mini" onClick={() => force(p)}>强制</button>
                  <button className="mini" onClick={() => unforce(p)}>取消</button>
                  {values[p.id]?.forced && <span className="chip">FORCED</span>}
                </td>
                <td><button className="mini" onClick={() => remove(p)}>×</button></td>
              </tr>
            ))}
            {points.length === 0 && <tr><td colSpan={9} className="empty">暂无点</td></tr>}
          </tbody>
        </table>
        <div className="add-row">
          <input className="input" style={{ width: 80 }} placeholder="名称" value={name} onChange={(e) => setName(e.target.value)} />
          <select className="input" value={fn} onChange={(e) => setFn(e.target.value)}>
            <option value="coil">coil</option><option value="discrete">discrete</option>
            <option value="holding">holding</option><option value="input">input</option>
          </select>
          <input className="input" style={{ width: 60 }} placeholder="地址" value={address} onChange={(e) => setAddress(e.target.value)} />
          <select className="input" value={moduleId} onChange={(e) => setModuleId(e.target.value)}>
            <option value="">无模块</option>
            {modules.map((m) => <option key={m.id} value={m.id}>{m.name}</option>)}
          </select>
          <select className="input" value={type} onChange={(e) => setType(e.target.value)}>
            <option value="bool">bool</option><option value="int16">int16</option><option value="uint16">uint16</option>
            <option value="int32">int32</option><option value="uint32">uint32</option><option value="float32">float32</option>
          </select>
          <input className="input" style={{ width: 60 }} placeholder="缩放" value={scale} onChange={(e) => setScale(e.target.value)} />
          <input className="input" style={{ width: 50 }} placeholder="单位" value={unit} onChange={(e) => setUnit(e.target.value)} />
          <select className="input" value={byteOrder} onChange={(e) => setByteOrder(e.target.value)}>
            <option value="">默认</option><option>AB</option><option>BA</option>
          </select>
          <select className="input" value={wordOrder} onChange={(e) => setWordOrder(e.target.value)}>
            <option value="">默认</option><option>AB</option><option>BA</option>
          </select>
          <button className="btn primary" onClick={add}>添加</button>
        </div>
      </div>
      {historyPoint && (
        <HistoryDialog device={props.device} pointId={historyPoint.id} pointName={historyPoint.name}
                       onClose={() => setHistoryPoint(null)} />
      )}
    </div>
  );
}
