package compiler

import (
	"encoding/binary"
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
			if string(got[:4]) != "NSB1" || string(want[:4]) != "NSB1" {
				t.Fatal("magic")
			}
			gn := int(binaryLE32(got[16:20]))
			wn := int(binaryLE32(want[16:20]))
			if gn != wn {
				t.Fatalf("instr %d != %d", gn, wn)
			}
			if string(got[28:28+gn*16]) != string(want[28:28+wn*16]) {
				t.Fatal("instruction bytes differ from legacy compiler")
			}
			if string(got[6:16]) != string(want[6:16]) {
				t.Fatal("input/output/local counts differ")
			}
		})
	}
}

func binaryLE32(b []byte) uint32 { return binary.LittleEndian.Uint32(b) }
