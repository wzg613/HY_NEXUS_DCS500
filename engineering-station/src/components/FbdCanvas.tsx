import ReactFlow, { Background, Controls, Edge, Node } from 'reactflow';
import 'reactflow/dist/style.css';

const nodes: Node[] = [
  { id: 'in', position: { x: 40, y: 80 }, data: { label: 'AI0 (REAL)' }, type: 'input' },
  { id: 'add', position: { x: 240, y: 80 }, data: { label: 'ADD' } },
  { id: 'out', position: { x: 460, y: 80 }, data: { label: 'AO0 (REAL)' }, type: 'output' },
];
const edges: Edge[] = [
  { id: 'e1', source: 'in', target: 'add' },
  { id: 'e2', source: 'add', target: 'out' },
];

export default function FbdCanvas(props: {
  busy: boolean;
  onGenerate: () => void;
  onDownload: () => void;
}) {
  return (
    <div className="fbd-area">
      <div className="fbd-canvas">
        <ReactFlow nodes={nodes} edges={edges} fitView>
          <Background />
          <Controls />
        </ReactFlow>
      </div>
      <div className="fbd-actions">
        <button className="btn" onClick={props.onGenerate} disabled={props.busy}>生成 ST</button>
        <button className="btn primary" onClick={props.onDownload} disabled={props.busy}>
          {props.busy ? '处理中…' : '编译并下载 FBD'}
        </button>
        <span className="muted">MVP 示例：FBD 画布为只读演示，完整编辑下一迭代</span>
      </div>
    </div>
  );
}
