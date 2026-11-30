import { Program } from '../services/api';

const POINTS = [
  ...Array.from({ length: 16 }, (_, i) => `DI${i}`),
  ...Array.from({ length: 16 }, (_, i) => `DO${i}`),
  ...Array.from({ length: 8 }, (_, i) => `AI${i}`),
  ...Array.from({ length: 8 }, (_, i) => `AO${i}`),
];

export default function Inspector(props: {
  program?: Program | null;
  inputs: string[];
  outputs: string[];
  onInput: (i: number, v: string) => void;
  onOutput: (i: number, v: string) => void;
  onSaveBindings: () => void;
  onActivate: () => void;
}) {
  const { program, inputs, outputs, onInput, onOutput, onSaveBindings, onActivate } = props;
  return (
    <aside className="inspector">
      <div className="pane-head">属性</div>
      <div className="inspector-scroll">
        {program ? (
          <>
            <h4>常规</h4>
            <div className="kv"><span>名称</span><b>{program.name || '-'}</b></div>
            <div className="kv"><span>ID</span><b>{program.id}</b></div>
            <div className="kv"><span>状态</span><b>{program.state}</b></div>
            <div className="kv"><span>输入/输出</span><b>{program.inputCount}/{program.outputCount}</b></div>
            <div className="kv"><span>指令数</span><b>{program.instrCount}</b></div>
            <div className="kv"><span>大小</span><b>{program.size} B</b></div>
            <div className="kv"><span>SHA-256</span><b className="hash">{program.checksum}</b></div>
            <div className="actions">
              <button className="btn primary" onClick={onActivate} disabled={program.state === 'active'}>激活</button>
            </div>
            <h4>点位绑定</h4>
            <div className="bind">
              {inputs.map((v, i) => (
                <label key={`in${i}`}>IN{i}
                  <select value={v} onChange={(e) => onInput(i, e.target.value)}>
                    <option value="">— 未绑定 —</option>
                    {POINTS.map((p) => <option key={p} value={p}>{p}</option>)}
                  </select>
                </label>
              ))}
              {outputs.map((v, i) => (
                <label key={`out${i}`}>OUT{i}
                  <select value={v} onChange={(e) => onOutput(i, e.target.value)}>
                    <option value="">— 未绑定 —</option>
                    {POINTS.map((p) => <option key={p} value={p}>{p}</option>)}
                  </select>
                </label>
              ))}
            </div>
            <button className="btn" onClick={onSaveBindings}>保存绑定</button>
          </>
        ) : (
          <div className="empty">在项目树中选择程序块</div>
        )}
      </div>
    </aside>
  );
}
