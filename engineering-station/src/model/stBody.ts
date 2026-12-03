export function splitPouBody(body: string) {
  const lines = body.split('\n');
  let firstVar = -1;
  let lastEnd = -1;
  for (let i = 0; i < lines.length; i++) {
    if (firstVar < 0 && /^\s*VAR(?:\s|_)/.test(lines[i])) firstVar = i;
    if (/^\s*END_VAR\b/.test(lines[i])) lastEnd = i;
  }
  if (firstVar < 0 || lastEnd < firstVar) {
    return { header: lines[0] ?? '', decl: '', impl: lines.slice(1).join('\n') };
  }
  return {
    header: lines.slice(0, firstVar).join('\n'),
    decl: lines.slice(firstVar, lastEnd + 1).join('\n'),
    impl: lines.slice(lastEnd + 1).join('\n'),
  };
}

export function joinPouBody(header: string, decl: string, impl: string) {
  return `${header}\n${decl}\n${impl}`;
}
