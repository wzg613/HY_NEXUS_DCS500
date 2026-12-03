package compiler

import "strings"

// Expand 对 PROGRAM 做 FB/FC 内联与实例展平。
// 受限语义（P0）：
//   - FC：函数体必须是单条赋值（Result := expr），按表达式内联；
//   - FB：实例变量 obj.in/obj.out 展平为 obj__in/obj__out，调用 obj(); 内联函数体。
func Expand(pou *Pou, defs map[string]*Pou) (*Pou, Diagnostics) {
	e := &expander{defs: defs, instances: map[string]*Pou{}, depth: 0}
	out := &Pou{Name: pou.Name, Kind: pou.Kind, Returns: pou.Returns}
	for _, v := range pou.Vars {
		if def, ok := defs[v.Type]; ok && def.Kind == FunctionBlock {
			e.instances[v.Name] = def
			for _, fv := range def.Vars {
				out.Vars = append(out.Vars, VarDecl{Name: v.Name + "__" + fv.Name, Type: fv.Type, Scope: ScopeLocal, Init: fv.Init, Retain: fv.Retain})
			}
			continue
		}
		out.Vars = append(out.Vars, v)
	}
	for _, s := range pou.Stmts {
		out.Stmts = append(out.Stmts, e.stmt(s)...)
	}
	return out, e.diag
}

type expander struct {
	defs      map[string]*Pou
	instances map[string]*Pou
	diag      Diagnostics
	depth     int
}

func (e *expander) err(code, msg string) {
	e.diag = append(e.diag, Diagnostic{Severity: Error, Code: code, Message: msg})
}

func (e *expander) stmt(s Stmt) []Stmt {
	if e.depth > 16 {
		e.err("E_INLINE", "inline depth exceeded")
		return nil
	}
	switch x := s.(type) {
	case *Assign:
		target := e.rename(x.Target)
		return []Stmt{&Assign{Line: x.Line, Target: target, Index: e.expr(x.Index), Value: e.expr(x.Value)}}
	case *ExprStmt:
		if c, ok := x.Expr.(*Call); ok {
			if def, ok := e.instances[c.Name]; ok {
				return e.inlineFB(c.Name, def)
			}
			if def, ok := e.defs[c.Name]; ok && def.Kind == Function {
				return e.inlineFCStmts(def)
			}
		}
		return []Stmt{&ExprStmt{Line: x.Line, Expr: e.expr(x.Expr)}}
	case *If:
		out := &If{Line: x.Line, Cond: e.expr(x.Cond)}
		for _, t := range x.Then {
			out.Then = append(out.Then, e.stmt(t)...)
		}
		for _, t := range x.Else {
			out.Else = append(out.Else, e.stmt(t)...)
		}
		return []Stmt{out}
	}
	return nil
}

func (e *expander) rename(name string) string {
	// 已经是 obj__field 或普通变量时保持；obj.field 由调用方处理。
	return strings.ReplaceAll(name, ".", "__")
}

func (e *expander) expr(expr Expr) Expr {
	switch x := expr.(type) {
	case *Ident:
		return &Ident{Name: e.rename(x.Name)}
	case *Literal:
		return x
	case *Unary:
		return &Unary{Op: x.Op, Expr: e.expr(x.Expr)}
	case *Binary:
		return &Binary{Op: x.Op, Left: e.expr(x.Left), Right: e.expr(x.Right)}
	case *Index:
		return &Index{Name: e.rename(x.Name), Index: e.expr(x.Index)}
	case *Call:
		if def, ok := e.defs[x.Name]; ok && def.Kind == Function {
			return e.inlineFC(def, x.Args)
		}
		args := make([]Expr, 0, len(x.Args))
		for _, a := range x.Args {
			args = append(args, e.expr(a))
		}
		return &Call{Name: x.Name, Args: args}
	}
	return expr
}

func (e *expander) inlineFB(inst string, def *Pou) []Stmt {
	e.depth++
	defer func() { e.depth-- }()
	var out []Stmt
	for _, s := range def.Stmts {
		out = append(out, e.renameStmt(s, inst+"__")...)
	}
	return out
}

func (e *expander) renameStmt(s Stmt, prefix string) []Stmt {
	switch x := s.(type) {
	case *Assign:
		target := prefix + strings.ReplaceAll(x.Target, ".", "__")
		return []Stmt{&Assign{Line: x.Line, Target: target, Index: e.renameExpr(x.Index, prefix), Value: e.renameExpr(x.Value, prefix)}}
	case *ExprStmt:
		return []Stmt{&ExprStmt{Line: x.Line, Expr: e.renameExpr(x.Expr, prefix)}}
	case *If:
		out := &If{Line: x.Line, Cond: e.renameExpr(x.Cond, prefix)}
		for _, t := range x.Then {
			out.Then = append(out.Then, e.renameStmt(t, prefix)...)
		}
		for _, t := range x.Else {
			out.Else = append(out.Else, e.renameStmt(t, prefix)...)
		}
		return []Stmt{out}
	}
	return nil
}

func (e *expander) renameExpr(expr Expr, prefix string) Expr {
	switch x := expr.(type) {
	case *Ident:
		name := strings.ReplaceAll(x.Name, ".", "__")
		if strings.Contains(name, "__") {
			return &Ident{Name: name}
		}
		return &Ident{Name: prefix + name}
	case *Literal:
		return x
	case *Unary:
		return &Unary{Op: x.Op, Expr: e.renameExpr(x.Expr, prefix)}
	case *Binary:
		return &Binary{Op: x.Op, Left: e.renameExpr(x.Left, prefix), Right: e.renameExpr(x.Right, prefix)}
	case *Index:
		return &Index{Name: prefix + strings.ReplaceAll(x.Name, ".", "__"), Index: e.renameExpr(x.Index, prefix)}
	case *Call:
		args := make([]Expr, 0, len(x.Args))
		for _, a := range x.Args {
			args = append(args, e.renameExpr(a, prefix))
		}
		return &Call{Name: x.Name, Args: args}
	}
	return expr
}

func (e *expander) inlineFC(def *Pou, args []Expr) Expr {
	if len(def.Stmts) != 1 {
		e.err("E_FC", "FC "+def.Name+" must have a single assignment body")
		return &Literal{Text: "0", IsInt: true}
	}
	as, ok := def.Stmts[0].(*Assign)
	if !ok {
		e.err("E_FC", "FC "+def.Name+" body must be an assignment")
		return &Literal{Text: "0", IsInt: true}
	}
	if len(args) != len(def.Vars) {
		e.err("E_FC", "FC "+def.Name+" expects "+itoa(len(def.Vars))+" args")
		return &Literal{Text: "0", IsInt: true}
	}
	sub := map[string]Expr{}
	for i, v := range def.Vars {
		sub[v.Name] = args[i]
	}
	return e.substitute(as.Value, sub)
}

func (e *expander) inlineFCStmts(def *Pou) []Stmt {
	return nil
}

func (e *expander) substitute(expr Expr, sub map[string]Expr) Expr {
	switch x := expr.(type) {
	case *Ident:
		if v, ok := sub[x.Name]; ok {
			return v
		}
		return x
	case *Literal:
		return x
	case *Unary:
		return &Unary{Op: x.Op, Expr: e.substitute(x.Expr, sub)}
	case *Binary:
		return &Binary{Op: x.Op, Left: e.substitute(x.Left, sub), Right: e.substitute(x.Right, sub)}
	case *Index:
		return &Index{Name: x.Name, Index: e.substitute(x.Index, sub)}
	case *Call:
		args := make([]Expr, 0, len(x.Args))
		for _, a := range x.Args {
			args = append(args, e.substitute(a, sub))
		}
		return &Call{Name: x.Name, Args: args}
	}
	return expr
}

func itoa(n int) string {
	if n == 0 {
		return "0"
	}
	var b []byte
	for n > 0 {
		b = append([]byte{byte('0' + n%10)}, b...)
		n /= 10
	}
	return string(b)
}
