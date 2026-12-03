package server

import (
	"fmt"
	"strings"

	"nexus-dcs/compiler"
)

// rewriteBody 用变量表重建 POU 的 VAR 段，保留头/尾与语句。
func rewriteBody(body string, vars []Variable) string {
	head, stmts, tail := splitPou(body)
	var input, output, inout, local, retained []Variable
	for _, v := range vars {
		switch v.Scope {
		case "VAR_INPUT":
			input = append(input, v)
		case "VAR_OUTPUT":
			output = append(output, v)
		case "VAR_IN_OUT":
			inout = append(inout, v)
		default:
			if v.Retain {
				retained = append(retained, v)
			} else {
				local = append(local, v)
			}
		}
	}
	var b strings.Builder
	b.WriteString(head)
	b.WriteString("\n")
	writeBlock := func(name string, list []Variable) {
		if len(list) == 0 {
			return
		}
		b.WriteString(name)
		b.WriteString("\n")
		for _, v := range list {
			b.WriteString("  ")
			b.WriteString(v.Name)
			b.WriteString(" : ")
			b.WriteString(v.Type)
			if v.Init != "" {
				b.WriteString(" := ")
				b.WriteString(v.Init)
			}
			b.WriteString(";")
			if v.Comment != "" {
				b.WriteString(" (* ")
				b.WriteString(v.Comment)
				b.WriteString(" *)")
			}
			b.WriteString("\n")
		}
		b.WriteString("END_VAR\n")
	}
	writeBlock("VAR_INPUT", input)
	writeBlock("VAR_OUTPUT", output)
	writeBlock("VAR_IN_OUT", inout)
	writeBlock("VAR RETAIN", retained)
	writeBlock("VAR", local)
	for _, s := range stmts {
		b.WriteString(s)
		b.WriteString("\n")
	}
	b.WriteString(tail)
	return b.String()
}

func isVarBlock(t string) bool {
	return t == "VAR" || strings.HasPrefix(t, "VAR_") || strings.HasPrefix(t, "VAR ")
}

func splitPou(body string) (head string, stmts []string, tail string) {
	lines := strings.Split(strings.ReplaceAll(body, "\r\n", "\n"), "\n")
	var mid []string
	inVar := false
	for _, line := range lines {
		t := strings.TrimSpace(line)
		if t == "" {
			continue
		}
		if inVar {
			if strings.HasPrefix(t, "END_VAR") {
				inVar = false
			}
			continue
		}
		if isVarBlock(t) {
			if !strings.Contains(t, "END_VAR") {
				inVar = true
			}
			continue
		}
		if head == "" {
			head = line
			continue
		}
		if strings.HasPrefix(t, "END_PROGRAM") || strings.HasPrefix(t, "END_FUNCTION") {
			tail = line
			continue
		}
		mid = append(mid, line)
	}
	return head, mid, tail
}

func bindingMatches(typ, binding string) bool {
	if binding == "" {
		return true
	}
	if strings.HasPrefix(binding, "dev:") {
		return true
	}
	if len(binding) < 3 {
		return false
	}
	prefix := binding[:2]
	boolVar := strings.EqualFold(typ, "BOOL")
	if boolVar {
		return prefix == "DI" || prefix == "DO"
	}
	if prefix != "AI" && prefix != "AO" {
		return false
	}
	return true
}

func (s *Store) UpdateVariables(pouID string, vars []Variable) (Pou, []Variable, error) {
	for _, v := range vars {
		if v.Target != "" && !bindingMatches(v.Type, v.Target) {
			return Pou{}, nil, fmt.Errorf("目标 %s 与变量 %s(%s) 类型不匹配", v.Target, v.Name, v.Type)
		}
		if !bindingMatches(v.Type, v.Binding) {
			return Pou{}, nil, fmt.Errorf("binding %s 与变量 %s(%s) 类型不匹配", v.Binding, v.Name, v.Type)
		}
	}
	p, err := s.GetPou(pouID)
	if err != nil {
		return Pou{}, nil, err
	}
	p.Body = rewriteBody(p.Body, vars)
	if _, err := s.db.Exec(`UPDATE pous SET body=? WHERE id=?`, p.Body, p.ID); err != nil {
		return Pou{}, nil, err
	}
	if err := s.syncDecls(p); err != nil {
		return Pou{}, nil, err
	}
	if len(vars) > 0 {
		for _, v := range vars {
			_, _ = s.db.Exec(`UPDATE variables SET init=?, retain=?, constant=?, comment=?, binding=?, target=? WHERE pou_id=? AND name=?`,
				v.Init, boolInt(v.Retain), boolInt(v.Constant), v.Comment, v.Binding, v.Target, p.ID, v.Name)
		}
	}
	list, err := s.ListVariables(p.ID)
	return p, list, err
}

type Reference struct {
	PouID   string `json:"pouId"`
	PouName string `json:"pouName"`
	Line    int    `json:"line"`
	Text    string `json:"text"`
}

func (s *Store) References(projectID, name string) ([]Reference, error) {
	pous, err := s.ListPous(projectID)
	if err != nil {
		return nil, err
	}
	out := []Reference{}
	for _, p := range pous {
		for _, r := range compiler.ScanReferences(p.Body, name) {
			out = append(out, Reference{PouID: p.ID, PouName: p.Name, Line: r.Line, Text: r.Text})
		}
	}
	return out, nil
}

func boolInt(b bool) int {
	if b {
		return 1
	}
	return 0
}

var _ = fmt.Sprintf
