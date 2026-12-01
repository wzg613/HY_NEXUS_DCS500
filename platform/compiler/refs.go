package compiler

import "strings"

type Ref struct {
	Line int
	Col  int
	Text string
}

// ScanReferences 用词法记号扫描变量引用：
// 跳过 VAR 声明区、字符串/注释天然不参与匹配。
func ScanReferences(src, name string) []Ref {
	l := NewLexer(src)
	lines := strings.Split(strings.ReplaceAll(src, "\r\n", "\n"), "\n")
	var out []Ref
	inVar := false
	firstLine := true
	for {
		tok := l.Next()
		if tok.Kind == TokEOF {
			break
		}
		if tok.Line > 1 {
			firstLine = false
		}
		if tok.Kind == TokKeyword {
			switch tok.Text {
			case "VAR", "VAR_INPUT", "VAR_OUTPUT", "VAR_IN_OUT", "VAR_TEMP", "VAR_STAT":
				inVar = true
			case "END_VAR":
				inVar = false
			}
			continue
		}
		if inVar || firstLine {
			continue
		}
		if tok.Kind == TokIdent && tok.Text == name {
			text := ""
			if tok.Line-1 < len(lines) {
				text = strings.TrimSpace(lines[tok.Line-1])
			}
			out = append(out, Ref{Line: tok.Line, Col: tok.Col, Text: text})
		}
	}
	return out
}
