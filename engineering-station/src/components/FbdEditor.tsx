import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import ReactFlow, {
  Background, Controls, Edge, Handle, Node, Position, addEdge,
  useEdgesState, useNodesState, Connection, NodeProps,
} from 'reactflow';
import 'reactflow/dist/style.css';
import { FbdDoc, FbdVariable } from '../model/project';

interface Spec { inputs: string[]; output: string; bool?: boolean; params?: string[]; }
const CATALOG: Record<string, Spec> = {
  AND: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  OR: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  XOR: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  NAND: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  NOT: { inputs: ['IN'], output: 'Out', bool: true },
  ADD: { inputs: ['IN1', 'IN2'], output: 'Out' },
  SUB: { inputs: ['IN1', 'IN2'], output: 'Out' },
  MUL: { inputs: ['IN1', 'IN2'], output: 'Out' },
  DIV: { inputs: ['IN1', 'IN2'], output: 'Out' },
  GT: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  LT: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  EQ: { inputs: ['IN1', 'IN2'], output: 'Out', bool: true },
  TON: { inputs: ['IN'], output: 'Q', bool: true, params: ['PT'] },
  TOF: { inputs: ['IN'], output: 'Q', bool: true, params: ['PT'] },
  CTU: { inputs: ['CU', 'R'], output: 'Q', bool: true, params: ['PV'] },
  R_TRIG: { inputs: ['CLK'], output: 'Q', bool: true },
};

type BlockData = { kind: 'block'; type: string; params: Record<string, number> };
type VarData = { kind: 'var'; name: string; dir: 'input' | 'output'; dataType: 'Bool' | 'Float' };
type NoteData = { kind: 'note'; text: string };
type FlowData = BlockData | VarData | NoteData;
type FlowNode = Node<FlowData>;

function BlockNode({ data }: NodeProps<BlockData>) {
  const spec = CATALOG[data.type] ?? { inputs: [], output: 'Out' };
  return (
    <div className="fbd-block">
      <div className="fbd-block-title">{data.type}</div>
      {spec.inputs.map((pin, i) => (
        <div key={pin} className="fbd-pin in" style={{ top: 28 + i * 18 }}>
          <Handle type="target" position={Position.Left} id={pin} style={{ top: 0 }} />
          <span>{pin}</span>
        </div>
      ))}
      <Handle type="source" position={Position.Right} id={spec.output} style={{ top: 28 }} />
      {spec.params?.map((p) => (
        <div key={p} className="fbd-param">{p}={data.params[p] ?? 0}</div>
      ))}
    </div>
  );
}

function VarNode({ data }: NodeProps<VarData>) {
  return (
    <div className={`fbd-var ${data.dir}`}>
      {data.dir === 'input'
        ? <Handle type="source" position={Position.Right} id="out" style={{ top: 16 }} />
        : <Handle type="target" position={Position.Left} id="in" style={{ top: 16 }} />}
      <span>{data.name}</span>
      <small>{data.dataType}</small>
    </div>
  );
}

function NoteNode({ data }: NodeProps<NoteData>) {
  return <div className="fbd-note">▤ {data.text}</div>;
}

const nodeTypes = { block: BlockNode, var: VarNode, note: NoteNode };

export default function FbdEditor(props: {
  value: FbdDoc;
  onChange: (doc: FbdDoc) => void;
  onGenerate: (doc: FbdDoc) => void;
  onDownload: (doc: FbdDoc) => void;
  busy: boolean;
  palette?: boolean;
  onReady?: (api: { addBlock: (type: string) => void; addVar: (dir: 'input' | 'output') => void; addNote: () => void }) => void;
}) {
  const initial = useMemo(() => toFlow(props.value), [props.value.id]);
  const [nodes, setNodes, onNodesChange] = useNodesState<FlowData>(initial.nodes);
  const [edges, setEdges, onEdgesChange] = useEdgesState(initial.edges);
  const [selected, setSelected] = useState<string>('');
  const [paramValue, setParamValue] = useState('');
  const undoRef = useRef<{ nodes: FlowNode[]; edges: Edge[] }[]>([]);
  const redoRef = useRef<{ nodes: FlowNode[]; edges: Edge[] }[]>([]);

  function snapshot() {
    undoRef.current.push({ nodes: structuredClone(nodes), edges: structuredClone(edges) });
    if (undoRef.current.length > 50) undoRef.current.shift();
    redoRef.current = [];
  }

  function undo() {
    const prev = undoRef.current.pop();
    if (!prev) return;
    redoRef.current.push({ nodes: structuredClone(nodes), edges: structuredClone(edges) });
    setNodes(prev.nodes); setEdges(prev.edges); commit(prev.nodes, prev.edges);
  }

  function redo() {
    const next = redoRef.current.pop();
    if (!next) return;
    undoRef.current.push({ nodes: structuredClone(nodes), edges: structuredClone(edges) });
    setNodes(next.nodes); setEdges(next.edges); commit(next.nodes, next.edges);
  }

  const commit = useCallback((n: FlowNode[], e: Edge[]) => {
    props.onChange(toDoc(props.value.id, props.value.name, props.value.cycleMs, n, e));
  }, [props]);

  const onConnect = useCallback((c: Connection) => {
    snapshot();
    setEdges((eds) => { const next = addEdge(c, eds); commit(nodes, next); return next; });
  }, [nodes, commit, setEdges]);

  function addBlock(type: string) {
    snapshot();
    const id = `b${Date.now().toString(36)}${Math.floor(Math.random() * 99)}`;
    const params: Record<string, number> = {};
    (CATALOG[type]?.params ?? []).forEach((p) => { params[p] = 0; });
    const n: FlowNode = {
      id, type: 'block', position: { x: 120 + Math.random() * 160, y: 80 + Math.random() * 160 },
      data: { kind: 'block', type, params },
    };
    const next = [...nodes, n]; setNodes(next); commit(next, edges);
  }

  function addNote() {
    snapshot();
    const n: FlowNode = {
      id: `n${Date.now().toString(36)}`, type: 'note',
      position: { x: 60, y: 40 + Math.random() * 120 },
      data: { kind: 'note', text: '程序段注释' },
    };
    const next = [...nodes, n]; setNodes(next); commit(next, edges);
  }

  function addVar(dir: 'input' | 'output') {
    snapshot();
    const idx = nodes.filter((n) => n.data.kind === 'var' && (n.data as VarData).dir === dir).length;
    const name = `${dir === 'input' ? 'IN' : 'OUT'}${idx}`;
    const n: FlowNode = {
      id: `v${Date.now().toString(36)}`, type: 'var',
      position: { x: dir === 'input' ? 40 : 640, y: 80 + idx * 50 },
      data: { kind: 'var', name, dir, dataType: 'Float' },
    };
    const next = [...nodes, n]; setNodes(next); commit(next, edges);
  }

  function updateVar(kind: 'name' | 'dataType', v: string) {
    snapshot();
    const next = nodes.map((n) => {
      if (n.id !== selected || n.data.kind !== 'var') return n;
      return { ...n, data: { ...n.data, [kind]: v } as FlowData };
    });
    setNodes(next); commit(next, edges);
  }

  function updateParam() {
    snapshot();
    const val = Number(paramValue) || 0;
    const next = nodes.map((n) => {
      if (n.id !== selected || n.data.kind !== 'block') return n;
      const d = n.data as BlockData;
      return { ...n, data: { ...d, params: { ...d.params, PT: val, PV: val } } as FlowData };
    });
    setNodes(next); commit(next, edges);
  }

  useEffect(() => { props.onReady?.({ addBlock, addVar, addNote }); });

  const selNode = nodes.find((n) => n.id === selected);

  return (
    <div className="fbd-editor" tabIndex={0}
         onKeyDown={(e) => {
           if (!(e.ctrlKey || e.metaKey)) return;
           const k = e.key.toLowerCase();
           if (k === 'z') { e.preventDefault(); if (e.shiftKey) redo(); else undo(); }
           else if (k === 'y') { e.preventDefault(); redo(); }
         }}>
      <div className="fbd-palette">
        <button className="btn" onClick={undo} title="撤销 (Ctrl+Z)">↶</button>
        <button className="btn" onClick={redo} title="重做 (Ctrl+Y)">↷</button>
        <span className="sep" />
              {props.palette !== false && Object.keys(CATALOG).map((t) => <button key={t} className="btn" onClick={() => addBlock(t)}>{t}</button>)}
        <span className="sep" />
        <button className="btn" onClick={() => addVar('input')}>+ 输入变量</button>
        <button className="btn" onClick={() => addVar('output')}>+ 输出变量</button>
      </div>
      <div className="fbd-canvas">
        <ReactFlow
          nodes={nodes} edges={edges} nodeTypes={nodeTypes}
          onNodesChange={onNodesChange} onEdgesChange={onEdgesChange} onConnect={onConnect}
          onNodeClick={(_, n) => { setSelected(n.id); setParamValue(''); }}
          fitView
        >
          <Background /><Controls />
        </ReactFlow>
      </div>
      <div className="fbd-actions">
        {selNode && selNode.data.kind === 'note' && (
          <input className="input" style={{ flex: 1 }} value={(selNode.data as NoteData).text}
                 onChange={(e) => {
                   const next = nodes.map((n) => n.id === selected ? { ...n, data: { ...(n.data as NoteData), text: e.target.value } } : n);
                   setNodes(next); commit(next, edges);
                 }} />
        )}
        {selNode && selNode.data.kind === 'var' && (
          <>
            <input className="input" value={(selNode.data as VarData).name}
                   onChange={(e) => updateVar('name', e.target.value)} />
            <select className="input" value={(selNode.data as VarData).dataType}
                    onChange={(e) => updateVar('dataType', e.target.value)}>
              <option value="Float">Float</option><option value="Bool">Bool</option><option value="Int">Int</option>
            </select>
          </>
        )}
        {selNode && selNode.data.kind === 'block' && (selNode.data as BlockData).params && (
          <>
            <input className="input" placeholder="PT/PV" value={paramValue} onChange={(e) => setParamValue(e.target.value)} />
            <button className="btn" onClick={updateParam}>设置参数</button>
          </>
        )}
        <span className="spacer" />
        <button className="btn" disabled={props.busy} onClick={() => props.onGenerate(toDoc(props.value.id, props.value.name, props.value.cycleMs, nodes, edges))}>生成 ST</button>
        <button className="btn primary" disabled={props.busy} onClick={() => props.onDownload(toDoc(props.value.id, props.value.name, props.value.cycleMs, nodes, edges))}>编译并下载</button>
      </div>
    </div>
  );
}

function toDoc(id: string, name: string, cycleMs: number, nodes: FlowNode[], edges: Edge[]): FbdDoc {
  const variables: FbdVariable[] = [];
  const blocks: FbdDoc['blocks'] = [];
  for (const n of nodes) {
    if (n.data.kind === 'var') {
      const d = n.data as VarData;
      variables.push({ name: d.name, dir: d.dir, dataType: d.dataType });
    } else if (n.data.kind === 'block') {
      const d = n.data as BlockData;
      blocks.push({ id: n.id, type: d.type, params: d.params ?? {} });
    }
  }
  const wires: FbdDoc['wires'] = edges.map((e) => {
    const src = nodes.find((n) => n.id === e.source);
    const dst = nodes.find((n) => n.id === e.target);
    const from = src?.data.kind === 'var'
      ? (src.data as VarData).name
      : `${e.source}.${e.sourceHandle ?? 'Out'}`;
    const to = dst?.data.kind === 'var'
      ? (dst.data as VarData).name
      : `${e.target}.${e.targetHandle ?? 'IN1'}`;
    return { from, to };
  });
  const notes = nodes.filter((n) => n.data.kind === 'note').map((n) => ({
    id: n.id, text: (n.data as NoteData).text, x: n.position.x, y: n.position.y,
  }));
  return { version: 2, id, name, cycleMs, variables, blocks, wires, notes };
}

function toFlow(doc: FbdDoc): { nodes: FlowNode[]; edges: Edge[] } {
  const nodes: FlowNode[] = [];
  doc.variables.forEach((v, i) => {
    nodes.push({
      id: `v${v.name}`, type: 'var',
      position: { x: v.dir === 'input' ? 40 : 640, y: 60 + i * 60 },
      data: { kind: 'var', name: v.name, dir: v.dir === 'internal' ? 'input' : v.dir, dataType: v.dataType === 'Int' ? 'Float' : v.dataType },
    });
  });
  doc.blocks.forEach((b, i) => {
    nodes.push({
      id: b.id, type: 'block',
      position: { x: 220, y: 60 + i * 140 },
      data: { kind: 'block', type: b.type, params: b.params ?? {} },
    });
  });
  (doc.notes ?? []).forEach((nt) => {
    nodes.push({ id: nt.id, type: 'note', position: { x: nt.x, y: nt.y }, data: { kind: 'note', text: nt.text } });
  });
  const edges: Edge[] = doc.wires.map((w, i) => {
    const [fromNode, fromPin] = w.from.includes('.') ? w.from.split('.') : [w.from, 'out'];
    const [toNode, toPin] = w.to.includes('.') ? w.to.split('.') : [w.to, 'in'];
    const srcId = fromNode.startsWith('v') ? fromNode : fromNode;
    const dstId = toNode.startsWith('v') ? toNode : toNode;
    return {
      id: `e${i}`, source: doc.variables.some((v) => v.name === fromNode) ? `v${fromNode}` : srcId,
      sourceHandle: fromPin, target: doc.variables.some((v) => v.name === toNode) ? `v${toNode}` : dstId,
      targetHandle: toPin,
    };
  });
  return { nodes, edges };
}
