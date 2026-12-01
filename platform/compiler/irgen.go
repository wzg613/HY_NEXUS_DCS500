package compiler

import "strconv"

type lowerer struct {
	diag Diagnostics
	vars map[string]VarDecl
	ir   *IR
}

func lower(pou *Pou, diags Diagnostics) (*IR, Diagnostics) {
	l := &lowerer{diag: diags, vars: map[string]VarDecl{}, ir: &IR{Pou: pou.Name, Kind: pou.Kind, Vars: pou.Vars}}
	for _, v := range pou.Vars {
		l.vars[v.Name] = v
	}
	if pou.Kind == Function && pou.Returns != "" {
		l.vars[pou.Name] = VarDecl{Name: pou.Name, Type: pou.Returns, Scope: ScopeOutput}
	}
	for _, s := range pou.Stmts {
		l.stmt(s)
	}
	for _, v := range pou.Vars {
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
	switch x := s.(type) {
	case *Assign:
		if _, ok := l.vars[x.Target]; !ok {
			l.diag = append(l.diag, Diagnostic{Severity: Error, Code: "E_UNDECLARED", Message: "undeclared variable " + x.Target})
		}
		l.expr(x.Value)
		l.ir.Instrs = append(l.ir.Instrs, Instr{Op: OpStore, Name: x.Target})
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
