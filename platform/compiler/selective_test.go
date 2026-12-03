package compiler

import "testing"

func TestCompileSelected(t *testing.T) {
	a := "PROGRAM A\nVAR_OUTPUT y : BOOL; END_VAR\ny := TRUE;\nEND_PROGRAM\n"
	b := "PROGRAM B\nVAR_OUTPUT y : BOOL; END_VAR\ny := FALSE;\nEND_PROGRAM\n"
	rs, ds := CompileProjectSelected([]Source{{Body: a}, {Body: b}}, nil, nil, map[string]bool{"B": true})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if len(rs) != 1 || rs[0].Pou.Name != "B" {
		t.Fatalf("%+v", rs)
	}
}
