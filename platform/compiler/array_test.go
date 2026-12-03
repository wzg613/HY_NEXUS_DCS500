package compiler

import (
	"testing"
)

func TestArrayConstantIndex(t *testing.T) {
	src := `PROGRAM Main
VAR
  a : ARRAY[0..3] OF REAL;
  x : REAL;
END_VAR
a[0] := 1.0;
a[2] := a[0] + 1.0;
x := a[2];
END_PROGRAM
`
	rs, ds := CompileProjectWithModel([]Source{{Body: src}}, nil, nil)
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	if len(rs) != 1 {
		t.Fatalf("results=%d", len(rs))
	}
	ir := rs[0].IR
	names := map[string]bool{}
	for _, v := range ir.Vars {
		names[v.Name] = true
	}
	for _, n := range []string{"a_0", "a_1", "a_2", "a_3"} {
		if !names[n] {
			t.Fatalf("missing %s in %+v", n, names)
		}
	}
}

func TestArrayDynamicIndex(t *testing.T) {
	src := `PROGRAM Main
VAR
  a : ARRAY[0..2] OF REAL;
  i : INT;
  x : REAL;
END_VAR
i := 1;
a[i] := 2.0;
x := a[i];
END_PROGRAM
`
	r := Compile(src)
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	branches := 0
	for _, in := range r.IR.Instrs {
		if in.Op == OpCmp && in.Name == "=" {
			branches++
		}
	}
	if branches == 0 {
		t.Fatalf("no select-chain branches: %+v", r.IR.Instrs)
	}
}
