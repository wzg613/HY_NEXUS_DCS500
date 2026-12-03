import { useEffect, useRef } from 'react';
import Editor, { OnMount } from '@monaco-editor/react';
import type * as Monaco from 'monaco-editor';

export default function StEditor(props: { value: string; onChange: (v: string) => void; errorLine?: number }) {
  const editorRef = useRef<Monaco.editor.IStandaloneCodeEditor | null>(null);
  const monacoRef = useRef<typeof Monaco | null>(null);

  const onMount: OnMount = (editor, monaco) => {
    editorRef.current = editor;
    monacoRef.current = monaco;
    if (props.errorLine) setMarker(monaco, props.errorLine);
  };

  function setMarker(monaco: typeof Monaco, line: number) {
    const model = editorRef.current?.getModel();
    if (!model) return;
    monaco.editor.setModelMarkers(model, 'stc', [{
      startLineNumber: line, endLineNumber: line,
      startColumn: 1, endColumn: model.getLineMaxColumn(line),
      message: '编译错误', severity: monaco.MarkerSeverity.Error,
    }]);
  }

  useEffect(() => {
    const monacoApi = monacoRef.current;
    if (editorRef.current && monacoApi) {
      if (props.errorLine) setMarker(monacoApi, props.errorLine);
      else {
        const model = editorRef.current.getModel();
        if (model) monacoApi.editor.setModelMarkers(model, 'stc', []);
      }
    }
  }, [props.errorLine]);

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
          fontSize: 12, fontFamily: 'ui-monospace, "Cascadia Code", "Noto Sans Mono", monospace', minimap: { enabled: false }, lineNumbers: 'on', renderLineHighlight: 'all',
          scrollBeyondLastLine: false, automaticLayout: true, tabSize: 2,
        }}
      />
    </div>
  );
}
