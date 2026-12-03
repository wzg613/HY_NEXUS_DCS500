export type BlockLanguage = 'st' | 'fbd';

export interface FbdVariable {
  name: string; dir: 'input' | 'output' | 'internal'; dataType: 'Bool' | 'Int' | 'Float';
}
export interface FbdBlock {
  id: string; type: string; params: Record<string, number>;
}
export interface FbdWire { from: string; to: string; }
export interface FbdDoc {
  version: 2; id: string; name: string; cycleMs: number;
  variables: FbdVariable[]; blocks: FbdBlock[]; wires: FbdWire[]; notes?: FbdNote[];
}

export interface FbdNote { id: string; text: string; x: number; y: number; }

export interface ProjectBlock {
  id: string;
  name: string;
  language: BlockLanguage;
  source: string;
  fbd?: FbdDoc;
}

export interface Project {
  schema: 'nexus.dcs.project/1';
  id: string;
  name: string;
  base: string;
  blocks: ProjectBlock[];
}

export const DEFAULT_ST = `PROGRAM Main
VAR_INPUT
  pv : REAL;
  sp : REAL;
END_VAR
VAR_OUTPUT
  out : REAL;
END_VAR
out := sp - pv;
END_PROGRAM
`;

export function uid(prefix: string): string {
  return `${prefix}-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 6)}`;
}

export function blankProject(base: string): Project {
  return {
    schema: 'nexus.dcs.project/1',
    id: uid('prj'),
    name: 'my_projet',
    base,
    blocks: [
      { id: uid('blk'), name: 'Main', language: 'st', source: DEFAULT_ST },
    ],
  };
}

export function blankFbd(name: string): FbdDoc {
  return { version: 2, id: name, name, cycleMs: 100, variables: [], blocks: [], wires: [] };
}

export function loadProject(raw: string): Project {
  const p = JSON.parse(raw) as Project;
  if (p.schema !== 'nexus.dcs.project/1' || !Array.isArray(p.blocks)) {
    throw new Error('不是有效的 .nxdproj 项目文件');
  }
  return p;
}

export function saveProject(p: Project): string {
  return JSON.stringify(p, null, 2);
}

export function openTabsKey(projectId: string): string {
  return `nexus.dcs.tabs.${projectId}`;
}
