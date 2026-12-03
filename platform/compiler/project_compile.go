package compiler

import "strings"

type Source struct {
	Namespace string
	Body      string
	Visible   bool
}

// CompileProject 编译带命名空间的工程：库 POU 重命名为 ns__Name，
// 调用按命名空间重写，避免库之间/库与工程的符号冲突。
func CompileProject(sources []Source) ([]Result, Diagnostics) {
	return compileProjectModel(sources, nil, nil, nil)
}

// InstanceDecl 实例 DB：Name 为实例名，FB 为功能块 POU 名称。
type InstanceDecl struct {
	Name string
	FB   string
}

func CompileProjectWithGlobals(sources []Source, globals []VarDecl) ([]Result, Diagnostics) {
	return compileProjectModel(sources, globals, nil, nil)
}

func CompileProjectWithModel(sources []Source, globals []VarDecl, instances []InstanceDecl) ([]Result, Diagnostics) {
	return compileProjectModel(sources, globals, instances, nil)
}

// CompileProjectWithGlobals 在工程 POU 中注入全局标签声明。
func CompileProjectSelected(sources []Source, globals []VarDecl, instances []InstanceDecl, selected map[string]bool) ([]Result, Diagnostics) {
	return compileProjectModel(sources, globals, instances, selected)
}

func compileProjectModel(sources []Source, globals []VarDecl, instances []InstanceDecl, selected map[string]bool) ([]Result, Diagnostics) {
	type parsed struct {
		ns  string
		pou *Pou
		ds  Diagnostics
	}
	var ps []parsed
	var all Diagnostics
	nsMap := map[string]map[string]string{}
	global := map[string]string{}
	ambiguous := map[string]bool{}
	for _, src := range sources {
		p := NewParser(src.Body)
		pou, ds := p.Parse()
		ds = append(ds, p.lex.Diagnostics()...)
		if pou.Name != "" && src.Namespace != "" {
			if nsMap[src.Namespace] == nil {
				nsMap[src.Namespace] = map[string]string{}
			}
			oldName := pou.Name
			newName := src.Namespace + "__" + pou.Name
			nsMap[src.Namespace][pou.Name] = newName
			if src.Visible {
				if old, ok := global[pou.Name]; ok && old != newName {
					ambiguous[pou.Name] = true
				} else {
					global[pou.Name] = newName
				}
			}
			pou.Name = newName
			renameSelf(pou, oldName, newName)
		}
		ps = append(ps, parsed{src.Namespace, pou, ds})
	}
	// 重写调用
	for _, p := range ps {
		m := map[string]string{}
		for k, v := range global {
			m[k] = v
		}
		for k, v := range nsMap[p.ns] {
			m[k] = v
		}
		for _, st := range p.pou.Stmts {
			rewriteStmt(st, m, ambiguous)
		}
	}
	if len(globals) > 0 || len(instances) > 0 {
		for i := range ps {
			if ps[i].ns != "" || ps[i].pou.Kind != Program {
				continue
			}
			have := map[string]bool{}
			for _, v := range ps[i].pou.Vars {
				have[v.Name] = true
			}
			for _, g := range globals {
				if !have[g.Name] {
					ps[i].pou.Vars = append(ps[i].pou.Vars, g)
				}
			}
			for _, inst := range instances {
				if !have[inst.Name] {
					ps[i].pou.Vars = append(ps[i].pou.Vars, VarDecl{Name: inst.Name, Type: inst.FB, Scope: ScopeLocal})
				}
			}
		}
	}
	defs := map[string]*Pou{}
	for _, p := range ps {
		if p.pou.Name != "" {
			defs[p.pou.Name] = p.pou
		}
	}
	var out []Result
	for _, p := range ps {
		if selected != nil && !selected[p.pou.Name] {
			continue
		}
		if p.pou.Kind == Program && !p.ds.HasErrors() {
			expanded, ed := Expand(p.pou, defs)
			p.pou = expanded
			p.ds = append(p.ds, ed...)
		}
		r := compilePou(p.pou, p.ds)
		out = append(out, r)
		all = append(all, r.Diagnostics...)
	}
	return out, all
}

func rewriteCall(name string, m map[string]string, ambiguous map[string]bool) string {
	if strings.Contains(name, ".") {
		return strings.ReplaceAll(name, ".", "__")
	}
	if ambiguous[name] {
		return name
	}
	if v, ok := m[name]; ok {
		return v
	}
	return name
}

func rewriteStmt(s Stmt, m map[string]string, ambiguous map[string]bool) {
	switch x := s.(type) {
	case *Assign:
		rewriteExpr(x.Value, m, ambiguous)
	case *ExprStmt:
		rewriteExpr(x.Expr, m, ambiguous)
	case *If:
		rewriteExpr(x.Cond, m, ambiguous)
		for _, t := range x.Then {
			rewriteStmt(t, m, ambiguous)
		}
		for _, t := range x.Else {
			rewriteStmt(t, m, ambiguous)
		}
	}
}

func rewriteExpr(e Expr, m map[string]string, ambiguous map[string]bool) {
	switch x := e.(type) {
	case *Binary:
		rewriteExpr(x.Left, m, ambiguous)
		rewriteExpr(x.Right, m, ambiguous)
	case *Unary:
		rewriteExpr(x.Expr, m, ambiguous)
	case *Call:
		x.Name = rewriteCall(x.Name, m, ambiguous)
		for _, a := range x.Args {
			rewriteExpr(a, m, ambiguous)
		}
	}
}

func renameSelf(p *Pou, oldName, newName string) {
	var expr func(Expr)
	expr = func(e Expr) {
		switch x := e.(type) {
		case *Ident:
			if x.Name == oldName {
				x.Name = newName
			}
		case *Binary:
			expr(x.Left)
			expr(x.Right)
		case *Unary:
			expr(x.Expr)
		case *Call:
			for _, a := range x.Args {
				expr(a)
			}
		}
	}
	var stmt func(Stmt)
	stmt = func(s Stmt) {
		switch x := s.(type) {
		case *Assign:
			if x.Target == oldName {
				x.Target = newName
			}
			expr(x.Value)
		case *ExprStmt:
			expr(x.Expr)
		case *If:
			expr(x.Cond)
			for _, t := range x.Then {
				stmt(t)
			}
			for _, t := range x.Else {
				stmt(t)
			}
		}
	}
	for _, s := range p.Stmts {
		stmt(s)
	}
}
