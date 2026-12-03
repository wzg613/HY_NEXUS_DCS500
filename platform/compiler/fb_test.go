package compiler

import "testing"

func TestFBInstanceInline(t *testing.T) {
	fb := "FUNCTION_BLOCK Motor\nVAR_INPUT run : BOOL; END_VAR\nVAR_OUTPUT on : BOOL; END_VAR\non := run;\nEND_FUNCTION_BLOCK\n"
	pr := "PROGRAM P\nVAR m : Motor; END_VAR\nm.run := TRUE;\nm();\nEND_PROGRAM\n"
	rs, ds := CompileProject([]Source{{Body: fb}, {Body: pr}})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if len(rs) != 2 {
		t.Fatalf("results %d", len(rs))
	}
	if rs[1].IR == nil {
		t.Fatal("no IR")
	}
}
