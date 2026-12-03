import { describe, expect, it } from 'vitest';
import { joinPouBody, splitPouBody } from './stBody';

const src = `PROGRAM Main
VAR_INPUT
  x : REAL;
END_VAR
VAR_OUTPUT
  y : REAL;
END_VAR
y := x + 1.0;
END_PROGRAM
`;

describe('splitPouBody', () => {
  it('separates header/decl/impl', () => {
    const p = splitPouBody(src);
    expect(p.header).toBe('PROGRAM Main');
    expect(p.decl).toContain('VAR_INPUT');
    expect(p.decl).toContain('END_VAR');
    expect(p.impl).toContain('y := x + 1.0;');
  });
  it('roundtrips', () => {
    const p = splitPouBody(src);
    expect(joinPouBody(p.header, p.decl, p.impl)).toBe(src);
  });
});
