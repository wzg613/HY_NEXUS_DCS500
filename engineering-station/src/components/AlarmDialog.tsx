import { PlatformApi } from '../services/platform';

export default function AlarmDialog(props: {
  projectId: string;
  alarms: { variable: string; target: string; failures: number; error: string }[];
  onClose: () => void;
}) {
  return (
    <div className="modal-mask">
      <div className="modal" style={{ width: 560 }}>
        <div className="modal-title">报警（写控制器失败）</div>
        <table className="table">
          <thead><tr><th>变量</th><th>目标</th><th>失败次数</th><th>错误</th></tr></thead>
          <tbody>
            {props.alarms.map((a, i) => (
              <tr key={i}><td>{a.variable}</td><td>{a.target}</td><td>{a.failures}</td><td>{a.error}</td></tr>
            ))}
            {props.alarms.length === 0 && <tr><td colSpan={4} className="empty">无报警</td></tr>}
          </tbody>
        </table>
        <div className="modal-actions"><button className="btn" onClick={props.onClose}>关闭</button></div>
      </div>
    </div>
  );
}
