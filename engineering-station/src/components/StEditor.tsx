import { useEffect, useRef } from 'react';
import Editor, { OnMount } from '@monaco-editor/react';
import type * as Monaco from 'monaco-editor';

export interface EditorDiag { line: number; col?: number; message: string; severity?: number; }

export default function StEditor(props: {
  value: string;
  onChange: (v: string) => void;
  errorLine?: number;
  variables?: string[];
  diagnostics?: EditorDiag[];
  onReady?: (api: { insert: (text: string) => void }) => void;
}) {
  const editorRef = useRef<Monaco.editor.IStandaloneCodeEditor | null>(null);
  const monacoRef = useRef<typeof Monaco | null>(null);
  const varsRef = useRef<string[]>(props.variables ?? []);
  const providerRef = useRef<Monaco.IDisposable | null>(null);

  varsRef.current = props.variables ?? [];

  const onMount: OnMount = (editor, monaco) => {
    editorRef.current = editor;
    monacoRef.current = monaco;
    providerRef.current?.dispose();
    providerRef.current = monaco.languages.registerCompletionItemProvider('cpp', {
      triggerCharacters: ['.'],
      provideCompletionItems: (model, position) => {
        const word = model.getWordUntilPosition(position);
        const range = {
          startLineNumber: position.lineNumber, endLineNumber: position.lineNumber,
          startColumn: word.startColumn, endColumn: word.endColumn,
        };
        const kw = ['IF', 'THEN', 'ELSE', 'END_IF', 'FOR', 'TO', 'BY', 'DO', 'END_FOR', 'WHILE', 'END_WHILE', 'CASE', 'END_CASE', 'RETURN', 'AND', 'OR', 'NOT', 'MOD', 'TRUE', 'FALSE'];
        const suggestions: Monaco.languages.CompletionItem[] = [
          ...kw.map((k) => ({ label: k, kind: monaco.languages.CompletionItemKind.Keyword, insertText: k, range })),
          ...varsRef.current.map((v) => ({ label: v, kind: monaco.languages.CompletionItemKind.Variable, insertText: v, range })),
        ];
        return { suggestions };
      },
    });
    setMarkers(monaco);
    props.onReady?.({
      insert: (text: string) => {
        const sel = editor.getSelection();
        if (!sel) { editor.setPosition({ lineNumber: 1, column: 1 }); }
        editor.executeEdits('toolbox', [{ range: sel ?? editor.getSelection()!, text }]);
        editor.focus();
      },
    });
  };

  function setMarkers(monaco: typeof Monaco) {
    const model = editorRef.current?.getModel();
    if (!model) return;
    const ds = props.diagnostics ?? [];
    const markers: Monaco.editor.IMarkerData[] = ds.map((d) => ({
      startLineNumber: d.line, endLineNumber: d.line, startColumn: d.col ?? 1,
      endColumn: model.getLineMaxColumn(Math.min(d.line, model.getLineCount())),
      message: d.message,
      severity: (d.severity ?? 0) === 0 ? monaco.MarkerSeverity.Error : monaco.MarkerSeverity.Warning,
    }));
    if (markers.length === 0 && props.errorLine) {
      markers.push({
        startLineNumber: props.errorLine, endLineNumber: props.errorLine, startColumn: 1,
        endColumn: model.getLineMaxColumn(props.errorLine), message: '编译错误', severity: monaco.MarkerSeverity.Error,
      });
    }
    monaco.editor.setModelMarkers(model, 'stc', markers);
  }

  useEffect(() => {
    const monacoApi = monacoRef.current;
    if (monacoApi) setMarkers(monacoApi);
    /* eslint-disable-next-line */
  }, [props.errorLine, props.diagnostics]);

  useEffect(() => () => { providerRef.current?.dispose(); }, []);

  return (
    <div className="st-editor">
      <Editor
        height="100%"
        theme="vs-dark"
        defaultLanguage="cpp"
        value={props.value}
        onChange={(v) => props.onChange(v ?? '')}
        onMount={onMount}
        options={{
          fontSize: 12, fontFamily: 'ui-monospace, "Cascadia Code", "Noto Sans Mono", monospace',
          minimap: { enabled: false }, lineNumbers: 'on', renderLineHighlight: 'all',
          scrollBeyondLastLine: false, automaticLayout: true, tabSize: 2,
          suggestOnTriggerCharacters: true, quickSuggestions: true,
        }}
      />
    </div>
  );
}
