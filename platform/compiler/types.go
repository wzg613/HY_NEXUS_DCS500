package compiler

import "strings"

var numericTypes = map[string]bool{
	"INT": true, "UINT": true, "DINT": true, "UDINT": true, "SINT": true,
	"REAL": true, "LREAL": true, "WORD": true, "DWORD": true,
}

func normType(s string) string { return strings.ToUpper(strings.TrimSpace(s)) }

func isNumeric(t string) bool { return numericTypes[normType(t)] }

func compatible(target, value string) bool {
	t, v := normType(target), normType(value)
	if t == "" || v == "" {
		return true
	}
	if t == v {
		return true
	}
	if isNumeric(t) && isNumeric(v) {
		return true
	}
	return false
}

func exprType(e Expr, vars map[string]string) string {
	switch x := e.(type) {
	case *Literal:
		if x.Text == "TRUE" || x.Text == "FALSE" {
			return "BOOL"
		}
		if strings.Contains(x.Text, ".") {
			return "REAL"
		}
		return "INT"
	case *Ident:
		return normType(vars[x.Name])
	case *Unary:
		if x.Op == "NOT" {
			return "BOOL"
		}
		return exprType(x.Expr, vars)
	case *Binary:
		switch x.Op {
		case "AND", "OR", "XOR", "=", "<>", "<", ">", "<=", ">=":
			return "BOOL"
		}
		l, r := exprType(x.Left, vars), exprType(x.Right, vars)
		if strings.Contains(l, "REAL") || strings.Contains(r, "REAL") {
			return "REAL"
		}
		return "INT"
	case *Call:
		name := strings.ToUpper(x.Name)
		switch name {
		case "MIN", "MAX", "SEL", "MUX", "ABS":
			if len(x.Args) > 0 {
				return exprType(x.Args[len(x.Args)-1], vars)
			}
		}
	}
	return ""
}

func checkTypes(pou *Pou) Diagnostics {
	var diags Diagnostics
	vars := map[string]string{}
	for _, v := range pou.Vars {
		vars[v.Name] = v.Type
	}
	if pou.Kind == Function && pou.Returns != "" {
		vars[pou.Name] = pou.Returns
	}
	var walk func(Stmt)
	walk = func(s Stmt) {
		switch x := s.(type) {
		case *Assign:
			vt, ok := vars[x.Target]
			if !ok {
				return
			}
			et := exprType(x.Value, vars)
			if !compatible(vt, et) {
				diags = append(diags, Diagnostic{Severity: Error, Code: "E_TYPE",
					Message: "cannot assign " + et + " to " + vt + " (" + x.Target + ")"})
			}
		case *If:
			if exprType(x.Cond, vars) != "BOOL" {
				diags = append(diags, Diagnostic{Severity: Error, Code: "E_TYPE", Message: "IF condition must be BOOL"})
			}
			for _, st := range x.Then {
				walk(st)
			}
			for _, st := range x.Else {
				walk(st)
			}
		}
	}
	for _, s := range pou.Stmts {
		walk(s)
	}
	return diags
}
