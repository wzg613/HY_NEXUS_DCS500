package compiler

import "fmt"

func constEval(e Expr) (int, bool) {
	switch x := e.(type) {
	case *Literal:
		return constInt(x)
	case *Unary:
		if x.Op == "-" {
			v, ok := constEval(x.Expr)
			return -v, ok
		}
	case *Binary:
		l, ok1 := constEval(x.Left)
		r, ok2 := constEval(x.Right)
		if !ok1 || !ok2 {
			return 0, false
		}
		switch x.Op {
		case "+":
			return l + r, true
		case "-":
			return l - r, true
		case "*":
			return l * r, true
		case "/":
			if r == 0 {
				return 0, false
			}
			return l / r, true
		}
	}
	return 0, false
}

func unrollStmts(stmts []Stmt) ([]Stmt, Diagnostics) {
	var out []Stmt
	var ds Diagnostics
	for _, s := range stmts {
		switch x := s.(type) {
		case *For:
			from, ok1 := constEval(x.From)
			to, ok2 := constEval(x.To)
			by, ok3 := constEval(x.By)
			if !ok1 || !ok2 || !ok3 || by == 0 {
				ds = append(ds, Diagnostic{Severity: Error, Code: "E_FOR", Message: "FOR bounds must be constant integers"})
				continue
			}
			count := 0
			for i := from; (by > 0 && i <= to) || (by < 0 && i >= to); i += by {
				count++
				if count > 256 {
					ds = append(ds, Diagnostic{Severity: Error, Code: "E_FOR", Message: "FOR unroll limit 256 exceeded"})
					break
				}
				body := substStmts(x.Body, x.Var, &Literal{Text: fmt.Sprint(i), IsInt: true})
				ub, uds := unrollStmts(body)
				out = append(out, ub...)
				ds = append(ds, uds...)
			}
		case *If:
			then, d1 := unrollStmts(x.Then)
			els, d2 := unrollStmts(x.Else)
			out = append(out, &If{Line: x.Line, Cond: x.Cond, Then: then, Else: els})
			ds = append(ds, d1...)
			ds = append(ds, d2...)
		default:
			out = append(out, s)
		}
	}
	return out, ds
}

func substStmts(stmts []Stmt, name string, val Expr) []Stmt {
	out := make([]Stmt, 0, len(stmts))
	for _, s := range stmts {
		switch x := s.(type) {
		case *Assign:
			out = append(out, &Assign{Line: x.Line, Target: x.Target, Index: substExpr(x.Index, name, val), Value: substExpr(x.Value, name, val)})
		case *ExprStmt:
			out = append(out, &ExprStmt{Line: x.Line, Expr: substExpr(x.Expr, name, val)})
		case *If:
			out = append(out, &If{Line: x.Line, Cond: substExpr(x.Cond, name, val), Then: substStmts(x.Then, name, val), Else: substStmts(x.Else, name, val)})
		case *For:
			out = append(out, &For{Line: x.Line, Var: x.Var, From: substExpr(x.From, name, val), To: substExpr(x.To, name, val), By: substExpr(x.By, name, val), Body: substStmts(x.Body, name, val)})
		}
	}
	return out
}

func substExpr(e Expr, name string, val Expr) Expr {
	if e == nil {
		return nil
	}
	switch x := e.(type) {
	case *Ident:
		if x.Name == name {
			return val
		}
		return x
	case *Literal:
		return x
	case *Unary:
		return &Unary{Op: x.Op, Expr: substExpr(x.Expr, name, val)}
	case *Binary:
		return &Binary{Op: x.Op, Left: substExpr(x.Left, name, val), Right: substExpr(x.Right, name, val)}
	case *Index:
		return &Index{Name: x.Name, Index: substExpr(x.Index, name, val)}
	case *Call:
		args := make([]Expr, 0, len(x.Args))
		for _, a := range x.Args {
			args = append(args, substExpr(a, name, val))
		}
		return &Call{Name: x.Name, Args: args}
	}
	return e
}
