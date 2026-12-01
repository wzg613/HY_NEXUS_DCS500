import { useEffect, useState } from 'react';
import { PlatformDevice } from '../services/platform';

export default function DeviceDialog(props: {
  device: PlatformDevice | null;
  onSave: (d: Partial<PlatformDevice>) => void;
  onCancel: () => void;
}) {
  const [name, setName] = useState('');
  const [protocol, setProtocol] = useState('modbus-tcp');
  const [host, setHost] = useState('192.168.1.10');
  const [port, setPort] = useState('502');
  const [unit, setUnit] = useState('1');
  const [byteOrder, setByteOrder] = useState('AB');
  const [wordOrder, setWordOrder] = useState('AB');
  const [error, setError] = useState('');

  useEffect(() => {
    if (!props.device) {
      setName(''); setProtocol('modbus-tcp'); setHost('192.168.1.10'); setPort('502'); setUnit('1'); setByteOrder('AB'); setWordOrder('AB');
      return;
    }
    setName(props.device.name);
    setByteOrder(props.device.byteOrder ?? 'AB');
    setWordOrder(props.device.wordOrder ?? 'AB');
    setProtocol(props.device.protocol || 'modbus-tcp');
    const [h, p] = (props.device.address || '').split(':');
    setHost(h || '');
    setPort(p || '502');
    try {
      const params = JSON.parse(props.device.params || '{}');
      setUnit(String(params.unitId ?? 1));
    } catch { setUnit('1'); }
  }, [props.device]);

  function save() {
    if (!name.trim()) { setError('名称不能为空'); return; }
    if (!host.trim()) { setError('IP 地址不能为空'); return; }
    const portNum = Number(port);
    if (!portNum || portNum < 1 || portNum > 65535) { setError('端口无效'); return; }
    props.onSave({
      name: name.trim(),
      type: protocol,
      protocol,
      address: `${host.trim()}:${portNum}`,
      params: JSON.stringify({ unitId: Number(unit) || 1 }),
      byteOrder, wordOrder,
    });
  }

  return (
    <div className="modal-mask">
      <div className="modal">
        <div className="modal-title">{props.device ? '编辑设备' : '添加设备'}</div>
        <label>名称<input className="input" value={name} onChange={(e) => setName(e.target.value)} /></label>
        <label>协议
          <select className="input" value={protocol} onChange={(e) => setProtocol(e.target.value)}>
            <option value="modbus-tcp">Modbus TCP</option>
          </select>
        </label>
        <label>IP 地址<input className="input" value={host} onChange={(e) => setHost(e.target.value)} /></label>
        <label>端口<input className="input" value={port} onChange={(e) => setPort(e.target.value)} /></label>
        <label>站号 Unit ID<input className="input" value={unit} onChange={(e) => setUnit(e.target.value)} /></label>
        <label>默认字节序
          <select className="input" value={byteOrder} onChange={(e) => setByteOrder(e.target.value)}><option>AB</option><option>BA</option></select>
        </label>
        <label>默认字序
          <select className="input" value={wordOrder} onChange={(e) => setWordOrder(e.target.value)}><option>AB</option><option>BA</option></select>
        </label>
        {error && <div className="error">{error}</div>}
        <div className="modal-actions">
          <button className="btn" onClick={props.onCancel}>取消</button>
          <button className="btn primary" onClick={save}>保存</button>
        </div>
      </div>
    </div>
  );
}
