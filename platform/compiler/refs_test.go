package compiler

import "testing"

func TestScanReferences(t *testing.T) {
	src := "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0; // x in comment\n(* x *)\ns := 'x';\nEND_PROGRAM\n"
	refs := ScanReferences(src, "x")
	if len(refs) != 1 {
		t.Fatalf("refs=%+v", refs)
	}
	if refs[0].Line != 4 {
		t.Fatalf("line=%d", refs[0].Line)
	}
}
