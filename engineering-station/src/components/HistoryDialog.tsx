import { useEffect, useState } from 'react';
import { PlatformApi, PlatformDevice } from '../services/platform';

const api = new PlatformApi();

interface Sample { ts: string; value: number; quality: string; }

export default function HistoryDialog(props: { device: PlatformDevice; pointId: string; pointName: string; onClose: () => void }) {
  const [samples, setSamples] = useState<Sample[]>([]);
  const [error, setError] = useState('');

  useEffect(() => {
    api.deviceHistory(props.device.id, props.pointId, 60)
      .then((r) => setSamples(r.samples ?? []))
      .catch((e) => setError((e as Error).message));
  }, [props.device.id, props.pointId]);

  const values = samples.map((s) => s.value);
  const min = values.length ? Math.min(...values) : 0;
  const max = values.length ? Math.max(...values) : 0;

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 520 }}>
        <div className="modal-title">历史 · {props.pointName}（60 分钟）</div>
        {error && <div className="error">{error}</div>}
        <div className="muted">样本 {samples.length}，最小 {min.toFixed(3)}，最大 {max.toFixed(3)}</div>
        <table className="table">
          <thead><tr><th>时间</th><th>值</th><th>质量</th></tr></thead>
          <tbody>
            {samples.slice(0, 20).map((s, i) => (
              <tr key={i}><td>{s.ts}</td><td>{s.value.toFixed(3)}</td><td>{s.quality}</td></tr>
            ))}
            {samples.length === 0 && <tr><td colSpan={3} className="empty">暂无历史</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
