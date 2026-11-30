// 文件对话框：Tauri 原生对话框 + 浏览器回退（开发模式）。

export const isTauri = typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window;

export async function openProjectDialog(): Promise<{ name: string; text: string } | null> {
  if (isTauri) {
    const { open } = await import('@tauri-apps/plugin-dialog');
    const { readTextFile } = await import('@tauri-apps/plugin-fs');
    const path = await open({
      multiple: false,
      filters: [{ name: 'Nexus DCS 项目', extensions: ['nxdproj', 'json'] }],
    });
    if (!path || Array.isArray(path)) return null;
    const text = await readTextFile(path);
    const name = path.split(/[\\/]/).pop() ?? 'project.nxdproj';
    return { name, text };
  }
  return new Promise((resolve) => {
    const input = document.createElement('input');
    input.type = 'file';
    input.accept = '.nxdproj,.json';
    input.onchange = () => {
      const f = input.files?.[0];
      if (!f) return resolve(null);
      const reader = new FileReader();
      reader.onload = () => resolve({ name: f.name, text: String(reader.result) });
      reader.onerror = () => resolve(null);
      reader.readAsText(f);
    };
    input.click();
  });
}

export async function saveProjectDialog(defaultName: string, text: string): Promise<string | null> {
  if (isTauri) {
    const { save } = await import('@tauri-apps/plugin-dialog');
    const { writeTextFile } = await import('@tauri-apps/plugin-fs');
    const path = await save({
      defaultPath: defaultName.endsWith('.nxdproj') ? defaultName : `${defaultName}.nxdproj`,
      filters: [{ name: 'Nexus DCS 项目', extensions: ['nxdproj'] }],
    });
    if (!path) return null;
    await writeTextFile(path, text);
    return path.split(/[\\/]/).pop() ?? defaultName;
  }
  const blob = new Blob([text], { type: 'application/json' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = defaultName.endsWith('.nxdproj') ? defaultName : `${defaultName}.nxdproj`;
  a.click();
  URL.revokeObjectURL(a.href);
  return a.download;
}
