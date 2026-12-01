import { useEffect, useState } from 'react';
import { PlatformApi } from '../services/platform';

const api = new PlatformApi();

interface Lic { status: string; plan: string; machineId: string; customer?: string; features?: string[]; limits?: Record<string, number>; }

export default function LicenseDialog(props: { onClose: () => void }) {
  const [lic, setLic] = useState<Lic | null>(null);
  const [text, setText] = useState('');
  const [msg, setMsg] = useState('');

  async function load() { try { setLic(await api.getLicense()); } catch (e) { setMsg((e as Error).message); } }
  useEffect(() => { load(); }, []);

  async function activate() {
    try {
      const data = JSON.parse(text);
      await api.activateLicense(data);
      setMsg('激活成功'); setText(''); await load();
    } catch (e) { setMsg(`激活失败：${(e as Error).message}`); }
  }

  async function transfer() {
    if (!window.confirm('换机将停用本机许可，继续？')) return;
    try {
      const r = await api.transferLicense();
      setMsg(`换机请求已生成：${r.machineId} @ ${r.requestedAt}`);
      await load();
    } catch (e) { setMsg(`换机失败：${(e as Error).message}`); }
  }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 560 }}>
        <div className="modal-title">许可</div>
        {msg && <div className="muted">{msg}</div>}
        {lic && (
          <table className="table">
            <tbody>
              <tr><th>状态</th><td>{lic.status}</td></tr>
              <tr><th>类型</th><td>{lic.plan}</td></tr>
              <tr><th>机器码</th><td>{lic.machineId}</td></tr>
              <tr><th>客户</th><td>{lic.customer ?? '-'}</td></tr>
              <tr><th>功能</th><td>{(lic.features ?? []).join(', ') || '-'}</td></tr>
              <tr><th>限额</th><td>{JSON.stringify(lic.limits ?? {})}</td></tr>
            </tbody>
          </table>
        )}
        <textarea className="input" style={{ height: 120 }} placeholder="粘贴许可 JSON" value={text} onChange={(e) => setText(e.target.value)} />
        <div className="modal-actions">
          <button className="btn" onClick={transfer} disabled={lic?.status !== 'valid'}>申请换机</button>
          <span className="spacer" />
          <button className="btn" onClick={props.onClose}>关闭</button>
          <button className="btn primary" onClick={activate}>激活</button>
        </div>
      </div>
    </div>
  );
}
