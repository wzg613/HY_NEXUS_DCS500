package compiler

import "testing"

func TestInstanceDBExpansion(t *testing.T) {
	fb := "FUNCTION_BLOCK Motor\nVAR_INPUT run : BOOL; END_VAR\nVAR_OUTPUT on : BOOL; END_VAR\non := run;\nEND_FUNCTION_BLOCK\n"
	pr := "PROGRAM P\nVAR_OUTPUT ok : BOOL; END_VAR\nm.run := TRUE;\nm();\nok := m.on;\nEND_PROGRAM\n"
	rs, ds := CompileProjectWithModel([]Source{{Body: fb}, {Body: pr}}, nil, []InstanceDecl{{Name: "m", FB: "Motor"}})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if len(rs) != 2 || rs[1].IR == nil {
		t.Fatal("no IR")
	}
}
