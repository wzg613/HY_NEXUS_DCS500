package compiler

import "testing"

func TestTypeMismatch(t *testing.T) {
	r := Compile("PROGRAM P\nVAR_OUTPUT b : BOOL; END_VAR\nb := 1;\nEND_PROGRAM\n")
	if !r.Diagnostics.HasErrors() {
		t.Fatal("expected type error")
	}
}

func TestTypeOk(t *testing.T) {
	r := Compile("PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
}

func TestCompileUnit(t *testing.T) {
	fb := "FUNCTION_BLOCK FB\nVAR_INPUT a : BOOL; END_VAR\nVAR_OUTPUT b : BOOL; END_VAR\nb := a;\nEND_FUNCTION_BLOCK\n"
	pr := "PROGRAM P\nVAR x : BOOL; END_VAR\nx := TRUE;\nEND_PROGRAM\n"
	rs, ds := CompileUnit([]string{fb, pr})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if len(rs) != 2 || rs[0].Pou.Kind != FunctionBlock || rs[1].Pou.Kind != Program {
		t.Fatalf("results: %+v", rs)
	}
}

func TestRetainInit(t *testing.T) {
	r := Compile("PROGRAM P\nVAR RETAIN count : DINT := 2; (* c *) END_VAR\ncount := count + 1;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	if len(r.Pou.Vars) != 1 || !r.Pou.Vars[0].Retain || r.Pou.Vars[0].Init != "2" {
		t.Fatalf("vars=%+v", r.Pou.Vars)
	}
}
