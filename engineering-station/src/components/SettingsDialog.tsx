import { useEffect, useState } from 'react';
import { PlatformApi } from '../services/platform';

const api = new PlatformApi();

export default function SettingsDialog(props: { onClose: () => void }) {
  const [keep, setKeep] = useState('20');
  const [auto, setAuto] = useState(true);
  const [days, setDays] = useState('0');
  const [error, setError] = useState('');

  useEffect(() => {
    api.getSettings().then((s) => { setKeep(String(s.versionKeep)); setAuto(s.autoSnapshot); setDays(String(s.cleanupDays)); })
      .catch((e) => setError((e as Error).message));
  }, []);

  async function save() {
    try {
      await api.putSettings({ versionKeep: Number(keep) || 20, autoSnapshot: auto, cleanupDays: Number(days) || 0 });
      props.onClose();
    } catch (e) { setError((e as Error).message); }
  }

  return (
    <div className="modal-mask">
      <div className="modal">
        <div className="modal-title">版本与快照设置</div>
        {error && <div className="error">{error}</div>}
        <label>保留版本数<input className="input" value={keep} onChange={(e) => setKeep(e.target.value)} /></label>
        <label>清理天数（0=不按时间）<input className="input" value={days} onChange={(e) => setDays(e.target.value)} /></label>
        <label style={{ flexDirection: 'row', alignItems: 'center', gap: 6 }}>
          <input type="checkbox" checked={auto} onChange={(e) => setAuto(e.target.checked)} /> 恢复前自动快照
        </label>
        <div className="modal-actions">
          <button className="btn" onClick={props.onClose}>取消</button>
          <button className="btn primary" onClick={save}>保存</button>
        </div>
      </div>
    </div>
  );
}
