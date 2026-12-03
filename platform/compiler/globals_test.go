package compiler

import "testing"

func TestGlobalTagInjection(t *testing.T) {
	src := "PROGRAM P\nVAR_OUTPUT y : REAL; END_VAR\ny := gStart;\nEND_PROGRAM\n"
	globals := []VarDecl{{Name: "gStart", Type: "REAL", Scope: ScopeLocal}}
	rs, ds := CompileProjectWithGlobals([]Source{{Body: src}}, globals)
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if len(rs) != 1 || rs[0].IR == nil {
		t.Fatal("no IR")
	}
}
