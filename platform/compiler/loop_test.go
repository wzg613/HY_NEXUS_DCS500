package compiler

import "testing"

func TestForArrayUnroll(t *testing.T) {
	src := `PROGRAM Main
VAR
  a : ARRAY[0..2] OF REAL;
  i : INT;
END_VAR
FOR i := 0 TO 2 DO
  a[i] := 1.0;
END_FOR;
END_PROGRAM
`
	r := Compile(src)
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	stores := 0
	for _, in := range r.IR.Instrs {
		if in.Op == OpStore && (in.Name == "a_0" || in.Name == "a_1" || in.Name == "a_2") {
			stores++
		}
	}
	if stores != 3 {
		t.Fatalf("stores=%d instrs=%+v", stores, r.IR.Instrs)
	}
}
