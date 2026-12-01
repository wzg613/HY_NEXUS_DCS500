package compiler

import "testing"

func TestNamespaceCompile(t *testing.T) {
	lib := "FUNCTION Add : REAL\nVAR_INPUT a : REAL; b : REAL; END_VAR\nAdd := a + b;\nEND_FUNCTION\n"
	pr := "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := Lib.Add(x, 1.0);\nEND_PROGRAM\n"
	rs, ds := CompileProject([]Source{{Namespace: "Lib", Body: lib}, {Body: pr}})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if rs[0].Pou.Name != "Lib__Add" {
		t.Fatalf("lib pou=%s", rs[0].Pou.Name)
	}
	if rs[1].IR == nil {
		t.Fatal("no IR")
	}
}
