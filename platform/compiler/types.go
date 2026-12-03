package compiler

import (
	"strconv"
	"strings"
)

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

type arrayInfo struct {
	Low, High int
	Base      string
}

func parseArrayType(t string) (arrayInfo, bool) {
	s := strings.TrimSpace(t)
	if !strings.HasPrefix(strings.ToUpper(s), "ARRAY[") {
		return arrayInfo{}, false
	}
	end := strings.Index(s, "]")
	if end < 0 {
		return arrayInfo{}, false
	}
	bounds := s[6:end]
	parts := strings.Split(bounds, "..")
	if len(parts) != 2 {
		return arrayInfo{}, false
	}
	low, err1 := strconv.Atoi(strings.TrimSpace(parts[0]))
	high, err2 := strconv.Atoi(strings.TrimSpace(parts[1]))
	if err1 != nil || err2 != nil || high < low || high-low > 4096 {
		return arrayInfo{}, false
	}
	rest := strings.TrimSpace(s[end+1:])
	if !strings.HasPrefix(strings.ToUpper(rest), "OF ") {
		return arrayInfo{}, false
	}
	base := strings.TrimSpace(rest[3:])
	if base == "" {
		return arrayInfo{}, false
	}
	return arrayInfo{Low: low, High: high, Base: normType(base)}, true
}

func arrayVarName(name string, i int) string { return name + "_" + strconv.Itoa(i) }

func constInt(e Expr) (int, bool) {
	switch x := e.(type) {
	case *Literal:
		if x.Text == "TRUE" || x.Text == "FALSE" {
			return 0, false
		}
		if strings.Contains(x.Text, ".") {
			return 0, false
		}
		v, err := strconv.Atoi(x.Text)
		return v, err == nil
	case *Unary:
		if x.Op != "-" {
			return 0, false
		}
		v, ok := constInt(x.Expr)
		return -v, ok
	}
	return 0, false
}

func expandVars(pou *Pou) (map[string]string, map[string]arrayInfo) {
	vars := map[string]string{}
	arrays := map[string]arrayInfo{}
	for _, v := range pou.Vars {
		if info, ok := parseArrayType(v.Type); ok {
			arrays[v.Name] = info
			for i := info.Low; i <= info.High; i++ {
				vars[arrayVarName(v.Name, i)] = info.Base
			}
		} else {
			vars[v.Name] = normType(v.Type)
		}
	}
	if pou.Kind == Function && pou.Returns != "" {
		vars[pou.Name] = pou.Returns
	}
	return vars, arrays
}

func exprType(e Expr, vars map[string]string, arrays map[string]arrayInfo) string {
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
	case *Index:
		if a, ok := arrays[x.Name]; ok {
			return a.Base
		}
		return ""
	case *Unary:
		if x.Op == "NOT" {
			return "BOOL"
		}
		return exprType(x.Expr, vars, arrays)
	case *Binary:
		switch x.Op {
		case "AND", "OR", "XOR", "=", "<>", "<", ">", "<=", ">=":
			return "BOOL"
		}
		l, r := exprType(x.Left, vars, arrays), exprType(x.Right, vars, arrays)
		if strings.Contains(l, "REAL") || strings.Contains(r, "REAL") {
			return "REAL"
		}
		return "INT"
	case *Call:
		name := strings.ToUpper(x.Name)
		switch name {
		case "MIN", "MAX", "SEL", "MUX", "ABS":
			if len(x.Args) > 0 {
				return exprType(x.Args[len(x.Args)-1], vars, arrays)
			}
		}
	}
	return ""
}

func checkTypes(pou *Pou) Diagnostics {
	var diags Diagnostics
	vars, arrays := expandVars(pou)
	var walk func(Stmt)
	walk = func(s Stmt) {
		switch x := s.(type) {
		case *Assign:
			vt, ok := vars[x.Target]
			if !ok {
				return
			}
			if x.Index != nil {
				a, isArr := arrays[x.Target]
				if !isArr {
					diags = append(diags, Diagnostic{Severity: Error, Code: "E_ARRAY", Message: x.Target + " is not an array"})
					return
				}
				i, cok := constInt(x.Index)
				if !cok {
					diags = append(diags, Diagnostic{Severity: Error, Code: "E_ARRAY_INDEX", Message: "only constant array index supported"})
					return
				}
				if i < a.Low || i > a.High {
					diags = append(diags, Diagnostic{Severity: Error, Code: "E_ARRAY_RANGE", Message: "array index out of range"})
					return
				}
				vt = a.Base
			}
			et := exprType(x.Value, vars, arrays)
			if !compatible(vt, et) {
				diags = append(diags, Diagnostic{Severity: Error, Code: "E_TYPE",
					Message: "cannot assign " + et + " to " + vt + " (" + x.Target + ")"})
			}
		case *If:
			if exprType(x.Cond, vars, arrays) != "BOOL" {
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
