import { Project, ProjectBlock } from '../model/project';
import { Program } from '../services/api';

export default function ProjectTree(props: {
  project: Project;
  activeBlockId: string;
  managerPrograms: Program[];
  selectedProgram: Program | null;
  onOpenBlock: (b: ProjectBlock) => void;
  onAddBlock: (lang: 'st' | 'fbd') => void;
  onRenameBlock: (b: ProjectBlock) => void;
  onDeleteBlock: (b: ProjectBlock) => void;
  onSelectProgram: (p: Program) => void;
  onUpload: (f: File) => void;
}) {
  const { project, activeBlockId, managerPrograms, selectedProgram } = props;
  return (
    <aside className="tree">
      <div className="pane-head">项目树</div>
      <div className="tree-scroll">
        <div className="node root">{project.name}</div>
        <div className="node group">程序块 <span className="badge">{project.blocks.length}</span></div>
        <ul className="list">
          {project.blocks.map((b) => (
            <li key={b.id} className={activeBlockId === b.id ? 'selected' : ''} onClick={() => props.onOpenBlock(b)}>
              <span className="lang">{b.language.toUpperCase()}</span>
              <span className="name">{b.name}</span>
              <button className="mini" title="重命名" onClick={(e) => { e.stopPropagation(); props.onRenameBlock(b); }}>✎</button>
              <button className="mini" title="删除" onClick={(e) => { e.stopPropagation(); props.onDeleteBlock(b); }}>×</button>
            </li>
          ))}
        </ul>
        <div className="add-row">
          <button className="btn" onClick={() => props.onAddBlock('st')}>+ ST</button>
          <button className="btn" onClick={() => props.onAddBlock('fbd')}>+ FBD</button>
        </div>

        <div className="node group">控制器程序 <span className="badge">{managerPrograms.length}</span></div>
        <ul className="list">
          {managerPrograms.map((p) => (
            <li key={p.id} className={selectedProgram?.id === p.id ? 'selected' : ''} onClick={() => props.onSelectProgram(p)}>
              <span className="name">{p.name || p.id}</span>
              <span className={`chip ${p.state}`}>{p.state}</span>
            </li>
          ))}
          {managerPrograms.length === 0 && <li className="empty">暂无</li>}
        </ul>
        <label className="add">
          ＋ 上传 .nsc 到控制器
          <input type="file" accept=".nsc" hidden onChange={(e) => {
            const f = e.target.files?.[0];
            if (f) props.onUpload(f);
            e.target.value = '';
          }} />
        </label>

        <div className="node group">设备与诊断</div>
        <ul className="list">
          <li>控制器 I/O（48 点）</li>
          <li>在线值 / 消息</li>
        </ul>
      </div>
    </aside>
  );
}
