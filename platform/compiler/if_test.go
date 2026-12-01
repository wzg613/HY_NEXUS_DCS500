package compiler

import "testing"

func TestIfLowering(t *testing.T) {
	r := Compile("PROGRAM P\nVAR_INPUT a : BOOL; END_VAR\nVAR_OUTPUT b : BOOL; END_VAR\nIF a THEN\n  b := TRUE;\nELSE\n  b := FALSE;\nEND_IF;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	var jumps, labels int
	for _, in := range r.IR.Instrs {
		switch in.Op {
		case OpJump, OpJumpIfZero:
			jumps++
		case OpLabel:
			labels++
		}
	}
	if jumps != 2 || labels != 2 {
		t.Fatalf("jumps=%d labels=%d ir=%v", jumps, labels, r.IR.Instrs)
	}
}
