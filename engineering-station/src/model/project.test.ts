import { describe, expect, it } from 'vitest';
import { blankProject, DEFAULT_ST, loadProject, saveProject } from './project';

describe('project model', () => {
  it('creates a blank project with one ST block', () => {
    const p = blankProject('http://127.0.0.1:8085');
    expect(p.schema).toBe('nexus.dcs.project/1');
    expect(p.base).toBe('http://127.0.0.1:8085');
    expect(p.blocks).toHaveLength(1);
    expect(p.blocks[0].source).toBe(DEFAULT_ST);
  });

  it('round-trips through save/load', () => {
    const p = blankProject('http://x');
    p.blocks.push({ id: 'b2', name: 'FBD', language: 'fbd', source: '', fbd: undefined });
    const loaded = loadProject(saveProject(p));
    expect(loaded.name).toBe(p.name);
    expect(loaded.blocks).toHaveLength(2);
    expect(loaded.blocks[1].language).toBe('fbd');
  });

  it('rejects invalid project files', () => {
    expect(() => loadProject('{"schema":"other","blocks":[]}')).toThrow('不是有效的 .nxdproj 项目文件');
    expect(() => loadProject('not json')).toThrow();
  });
});
