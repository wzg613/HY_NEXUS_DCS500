import { useEffect, useState } from 'react';
import { PlatformApi } from '../services/platform';

const api = new PlatformApi();

interface Event { id: string; variable: string; target: string; message: string; severity: string; createdAt: string; acked: boolean; }

export default function AlarmDialog(props: {
  projectId: string;
  alarms: { variable: string; target: string; failures: number; error: string }[];
  onClose: () => void;
}) {
  const [events, setEvents] = useState<Event[]>([]);
  const [error, setError] = useState('');

  async function load() { try { setEvents((await api.alarmEvents(props.projectId)).events ?? []); } catch (e) { setError((e as Error).message); } }
  useEffect(() => { load(); /* eslint-disable-next-line */ }, [props.projectId]);

  async function ack(id: string) { try { await api.ackAlarmEvent(id); await load(); } catch (e) { setError((e as Error).message); } }

  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 640 }}>
        <div className="modal-title">报警</div>
        {error && <div className="error">{error}</div>}
        <div className="node group">当前（写控制器失败）</div>
        <table className="table">
          <thead><tr><th>变量</th><th>目标</th><th>失败次数</th><th>错误</th></tr></thead>
          <tbody>
            {props.alarms.map((a, i) => (
              <tr key={i}><td>{a.variable}</td><td>{a.target}</td><td>{a.failures}</td><td>{a.error}</td></tr>
            ))}
            {props.alarms.length === 0 && <tr><td colSpan={4} className="empty">无当前报警</td></tr>}
          </tbody>
        </table>
        <div className="node group">历史事件</div>
        <table className="table">
          <thead><tr><th>时间</th><th>变量</th><th>目标</th><th>消息</th><th>状态</th></tr></thead>
          <tbody>
            {events.map((e) => (
              <tr key={e.id}>
                <td>{e.createdAt}</td><td>{e.variable}</td><td>{e.target}</td><td>{e.message}</td>
                <td>{e.acked ? '已确认' : <button className="mini" onClick={() => ack(e.id)}>确认</button>}</td>
              </tr>
            ))}
            {events.length === 0 && <tr><td colSpan={5} className="empty">暂无事件</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
