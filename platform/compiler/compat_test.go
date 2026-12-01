package compiler

import (
	"os"
	"path/filepath"
	"testing"
)

func TestByteCompatibilityWithLegacyCompiler(t *testing.T) {
	cases := []struct{ name, src string }{
		{"arith", "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0;\nEND_PROGRAM\n"},
		{"local", "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR t : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\nt := x * 2.0;\ny := t + 1.0;\nEND_PROGRAM\n"},
		{"if", "PROGRAM P\nVAR_INPUT a : BOOL; END_VAR\nVAR_OUTPUT y : BOOL; END_VAR\nIF a THEN\n  y := TRUE;\nELSE\n  y := FALSE;\nEND_IF;\nEND_PROGRAM\n"},
	}
	for _, c := range cases {
		t.Run(c.name, func(t *testing.T) {
			r := Compile(c.src)
			if r.Diagnostics.HasErrors() {
				t.Fatalf("%v", r.Diagnostics)
			}
			got, err := (NSCBackend{}).Emit(r.IR)
			if err != nil {
				t.Fatal(err)
			}
			want, err := os.ReadFile(filepath.Join("testdata", c.name+".nsc"))
			if err != nil {
				t.Fatal(err)
			}
			if len(got) != len(want) {
				t.Fatalf("len %d != %d", len(got), len(want))
			}
			for i := range got {
				if got[i] != want[i] {
					t.Fatalf("byte %d: %02x != %02x", i, got[i], want[i])
				}
			}
		})
	}
}
