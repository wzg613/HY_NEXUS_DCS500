import { IoSnapshot } from '../services/api';

export interface Msg { level: 'info' | 'warn' | 'error'; text: string; ts: string; }

export default function BottomPanel(props: {
  tab: 'messages' | 'online';
  onTab: (t: 'messages' | 'online') => void;
  messages: Msg[];
  io: IoSnapshot | null;
}) {
  const { tab, onTab, messages, io } = props;
  return (
    <div className="bottom">
      <div className="bottom-tabs">
        <button className={tab === 'messages' ? 'on' : ''} onClick={() => onTab('messages')}>
          消息 <span className="badge">{messages.length}</span>
        </button>
        <button className={tab === 'online' ? 'on' : ''} onClick={() => onTab('online')}>在线值</button>
        <span className="spacer" />
        {io && <span className="muted">{new Date(io.ts).toLocaleTimeString()}</span>}
      </div>
      {tab === 'messages' ? (
        <div className="msglist">
          {messages.map((m, i) => (
            <div key={i} className={`msg ${m.level}`}>
              <span className="ts">{m.ts}</span>
              <span>{m.text}</span>
            </div>
          ))}
          {messages.length === 0 && <div className="empty">暂无消息</div>}
        </div>
      ) : (
        <div className="watch">
          <table>
            <thead><tr><th>点</th><th>值</th><th>点</th><th>值</th></tr></thead>
            <tbody>
              {Array.from({ length: 16 }, (_, i) => (
                <tr key={i}>
                  <td>DI{i}</td><td>{io?.di?.[i] ? 'TRUE' : 'FALSE'}</td>
                  <td>DO{i}</td><td>{io?.do?.[i] ? 'TRUE' : 'FALSE'}</td>
                </tr>
              ))}
              {Array.from({ length: 8 }, (_, i) => (
                <tr key={`a${i}`}>
                  <td>AI{i}</td><td>{io?.ai?.[i]?.toFixed(3) ?? '-'}</td>
                  <td>AO{i}</td><td>{io?.ao?.[i]?.toFixed(3) ?? '-'}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
}
