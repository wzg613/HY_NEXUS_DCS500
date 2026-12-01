package compiler

import "testing"

func TestLexer(t *testing.T) {
	l := NewLexer("PROGRAM P VAR_INPUT x : REAL; END_VAR")
	var kinds []Kind
	for {
		tok := l.Next()
		if tok.Kind == TokEOF {
			break
		}
		kinds = append(kinds, tok.Kind)
	}
	if len(kinds) < 5 || kinds[0] != TokKeyword {
		t.Fatalf("unexpected tokens: %v", kinds)
	}
}

func TestParseProgram(t *testing.T) {
	r := Compile("PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("diagnostics: %v", r.Diagnostics)
	}
	if r.Pou.Name != "P" || r.Pou.Kind != Program {
		t.Fatalf("pou: %+v", r.Pou)
	}
	if len(r.Pou.Vars) != 2 {
		t.Fatalf("vars: %+v", r.Pou.Vars)
	}
	if r.IR == nil || len(r.IR.Instrs) == 0 {
		t.Fatal("no IR")
	}
}

func TestCompileIR(t *testing.T) {
	r := Compile("PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	want := []Op{OpLoad, OpConst, OpAdd, OpStore}
	if len(r.IR.Instrs) != len(want) {
		t.Fatalf("instrs=%v", r.IR.Instrs)
	}
	for i, op := range want {
		if r.IR.Instrs[i].Op != op {
			t.Fatalf("at %d got %s want %s", i, r.IR.Instrs[i].Op, op)
		}
	}
}

func TestUndeclared(t *testing.T) {
	r := Compile("PROGRAM P\ny := x + 1.0;\nEND_PROGRAM\n")
	if !r.Diagnostics.HasErrors() {
		t.Fatal("expected error")
	}
}

func TestFunctionBlock(t *testing.T) {
	r := Compile("FUNCTION_BLOCK FB\nVAR_INPUT a : BOOL; END_VAR\nVAR_OUTPUT b : BOOL; END_VAR\nb := a;\nEND_FUNCTION_BLOCK\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	if r.Pou.Kind != FunctionBlock {
		t.Fatalf("kind=%s", r.Pou.Kind)
	}
}
