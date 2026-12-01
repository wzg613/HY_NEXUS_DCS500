package compiler

import "testing"

func TestFCInline(t *testing.T) {
	fc := "FUNCTION Add : REAL\nVAR_INPUT a : REAL; b : REAL; END_VAR\nAdd := a + b;\nEND_FUNCTION\n"
	pr := "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := Add(x, 1.0);\nEND_PROGRAM\n"
	rs, ds := CompileUnit([]string{fc, pr})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	ir := rs[1].IR
	if ir == nil {
		t.Fatal("no IR")
	}
	want := []Op{OpLoad, OpConst, OpAdd, OpStore}
	if len(ir.Instrs) != len(want) {
		t.Fatalf("%v", ir.Instrs)
	}
	for i, op := range want {
		if ir.Instrs[i].Op != op {
			t.Fatalf("at %d: %s", i, ir.Instrs[i].Op)
		}
	}
}

func TestFBInline(t *testing.T) {
	fb := "FUNCTION_BLOCK FBQ\nVAR_INPUT in : BOOL; END_VAR\nVAR_OUTPUT q : BOOL; END_VAR\nq := in;\nEND_FUNCTION_BLOCK\n"
	pr := "PROGRAM P\nVAR_INPUT a : BOOL; END_VAR\nVAR fb : FBQ; END_VAR\nVAR_OUTPUT y : BOOL; END_VAR\nfb.in := a;\nfb();\ny := fb.q;\nEND_PROGRAM\n"
	rs, ds := CompileUnit([]string{fb, pr})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	pou := rs[1].Pou
	found := map[string]bool{}
	for _, v := range pou.Vars {
		found[v.Name] = true
	}
	for _, n := range []string{"fb__in", "fb__q"} {
		if !found[n] {
			t.Fatalf("missing %s in %v", n, found)
		}
	}
	if rs[1].IR == nil {
		t.Fatal("no IR")
	}
}
