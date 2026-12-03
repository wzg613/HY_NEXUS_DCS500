package compiler

import (
	"fmt"
	"strconv"
)

type lowerer struct {
	diag   Diagnostics
	vars   map[string]VarDecl
	arrays map[string]arrayInfo
	ir     *IR
	tmpSeq int
}

func lower(pou *Pou, diags Diagnostics) (*IR, Diagnostics) {
	l := &lowerer{diag: diags, vars: map[string]VarDecl{}, arrays: map[string]arrayInfo{}, ir: &IR{Pou: pou.Name, Kind: pou.Kind}}
	for _, v := range pou.Vars {
		if info, ok := parseArrayType(v.Type); ok {
			l.arrays[v.Name] = info
			for i := info.Low; i <= info.High; i++ {
				sv := v
				sv.Name = arrayVarName(v.Name, i)
				sv.Type = info.Base
				sv.Init = ""
				l.vars[sv.Name] = sv
				l.ir.Vars = append(l.ir.Vars, sv)
			}
			continue
		}
		l.vars[v.Name] = v
		l.ir.Vars = append(l.ir.Vars, v)
	}
	if pou.Kind == Function && pou.Returns != "" {
		l.vars[pou.Name] = VarDecl{Name: pou.Name, Type: pou.Returns, Scope: ScopeOutput}
	}
	for _, s := range pou.Stmts {
		l.stmt(s)
	}
	for _, v := range pou.Vars {
		if _, isArr := l.arrays[v.Name]; isArr {
			continue
		}
		if v.Init != "" && v.Scope != ScopeInput && v.Scope != ScopeOutput {
			l.ir.InitLocals = append(l.ir.InitLocals, InitLocal{Name: v.Name, Value: v.Init, Retain: v.Retain})
		}
	}
	return l.ir, l.diag
}

func (l *lowerer) newLabel(prefix string) string {
	return prefix + "_" + strconv.Itoa(len(l.ir.Instrs))
}

func (l *lowerer) stmt(s Stmt) {
	start := len(l.ir.Instrs)
	l.stmtInner(s)
	line := stmtLine(s)
	for i := start; i < len(l.ir.Instrs); i++ {
		if l.ir.Instrs[i].Line == 0 {
			l.ir.Instrs[i].Line = line
		}
	}
}

func stmtLine(s Stmt) int {
	switch x := s.(type) {
	case *Assign:
		return x.Line
	case *If:
		return x.Line
	case *For:
		return x.Line
	case *ExprStmt:
		return x.Line
	}
	return 0
}

func (l *lowerer) stmtInner(s Stmt) {
	switch x := s.(type) {
	case *Assign:
		target := x.Target
		if x.Index != nil {
			if _, cok := constInt(x.Index); !cok {
				l.storeDynamic(x.Target, x.Index, x.Value)
				return
			}
			target = l.resolveIndex(x.Target, x.Index)
		} else if _, ok := l.vars[x.Target]; !ok {
			l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_UNDECLARED", Message: "undeclared variable " + x.Target})
		}
		l.expr(x.Value)
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: target})
	case *ExprStmt:
		l.expr(x.Expr)
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpPop})
	case *If:
		els := l.newLabel("else")
		end := l.newLabel("end")
		l.expr(x.Cond)
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpJumpIfZero, Label: els})
		for _, st := range x.Then {
			l.stmt(st)
		}
		if len(x.Else) > 0 {
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpJump, Label: end})
		}
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLabel, Label: els})
		for _, st := range x.Else {
			l.stmt(st)
		}
		if len(x.Else) > 0 {
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLabel, Label: end})
		}
	}
}

func (l *lowerer) expr(e Expr) {
	switch x := e.(type) {
	case *Literal:
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpConst, Value: x.Text})
	case *Ident:
		if _, ok := l.vars[x.Name]; !ok {
			l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_UNDECLARED", Message: "undeclared variable " + x.Name})
		}
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: x.Name})
	case *Index:
		if _, cok := constInt(x.Index); !cok {
			l.loadDynamic(x.Name, x.Index)
			return
		}
		name := l.resolveIndex(x.Name, x.Index)
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: name})
	case *Unary:
		l.expr(x.Expr)
		if x.Op == "-" {
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpNeg})
		} else {
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpNot})
		}
	case *Binary:
		l.expr(x.Left)
		l.expr(x.Right)
		switch x.Op {
		case "+":
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpAdd})
		case "-":
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpSub})
		case "*":
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpMul})
		case "/":
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpDiv})
		case "MOD":
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpMod})
		default:
			l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpCmp, Name: x.Op})
		}
	case *Call:
		for _, a := range x.Args {
			l.expr(a)
		}
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpCall, Name: x.Name, Args: len(x.Args)})
	}
}

func (l *lowerer) resolveIndex(name string, idx Expr) string {
	a, ok := l.arrays[name]
	if !ok {
		l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_ARRAY", Message: name + " is not an array"})
		return name
	}
	i, ok := constInt(idx)
	if !ok {
		l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_ARRAY_INDEX", Message: "only constant array index supported"})
		return name
	}
	if i < a.Low || i > a.High {
		l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_ARRAY_RANGE", Message: "array index out of range"})
		return name
	}
	return arrayVarName(name, i)
}

func (l *lowerer) tmpVar(typ string) string {
	l.tmpSeq++
	name := fmt.Sprintf("__tmp%d", l.tmpSeq)
	v := VarDecl{Name: name, Type: typ, Scope: ScopeLocal}
	l.vars[name] = v
	l.ir.Vars = append(l.ir.Vars, v)
	return name
}

func (l *lowerer) dynBounds(name string) (arrayInfo, bool) {
	a, ok := l.arrays[name]
	if !ok {
		l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_ARRAY", Message: name + " is not an array"})
		return arrayInfo{}, false
	}
	if a.High-a.Low > 64 {
		l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_ARRAY_DYNAMIC", Message: "dynamic index supports at most 65 elements"})
		return arrayInfo{}, false
	}
	return a, true
}

func (l *lowerer) loadDynamic(name string, idx Expr) {
	a, ok := l.dynBounds(name)
	if !ok {
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpConst, Value: "0"})
		return
	}
	iv := l.tmpVar("INT")
	l.expr(idx)
	l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: iv})
	tv := l.tmpVar(a.Base)
	l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: arrayVarName(name, a.Low)})
	l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: tv})
	for i := a.Low + 1; i <= a.High; i++ {
		lbl := l.newLabel("arridx")
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: iv})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpConst, Value: fmt.Sprint(i)})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpCmp, Name: "="})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpJumpIfZero, Label: lbl})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: arrayVarName(name, i)})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: tv})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLabel, Label: lbl})
	}
	l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: tv})
}

func (l *lowerer) storeDynamic(name string, idx, val Expr) {
	a, ok := l.dynBounds(name)
	if !ok {
		return
	}
	iv := l.tmpVar("INT")
	l.expr(idx)
	l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: iv})
	vv := l.tmpVar(a.Base)
	l.expr(val)
	l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: vv})
	for i := a.Low; i <= a.High; i++ {
		lbl := l.newLabel("arrset")
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: iv})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpConst, Value: fmt.Sprint(i)})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpCmp, Name: "="})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpJumpIfZero, Label: lbl})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLoad, Name: vv})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: arrayVarName(name, i)})
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpLabel, Label: lbl})
	}
}
