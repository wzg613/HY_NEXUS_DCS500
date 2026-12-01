package compiler

import (
	"encoding/binary"
	"math"
	"testing"
)

func runVM(t *testing.T, pkg []byte, locals, outs []float64) {
	t.Helper()
	stack := []float64{}
	pc := 0
	for steps := 0; steps < 10000; steps++ {
		off := nscHeaderSize + pc*16
		op := pkg[off]
		arg := binary.LittleEndian.Uint32(pkg[off+4 : off+8])
		imm := math.Float64frombits(binary.LittleEndian.Uint64(pkg[off+8 : off+16]))
		switch op {
		case 0:
			return
		case 1:
			stack = append(stack, imm)
		case 2:
			stack = append(stack, 0)
		case 3:
			v := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			outs[arg] = v
		case 4:
			stack = append(stack, locals[arg])
		case 5:
			v := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			locals[arg] = v
		case 6:
			b := stack[len(stack)-1]
			a := stack[len(stack)-2]
			stack = stack[:len(stack)-2]
			stack = append(stack, a+b)
		case 14:
			pc = int(arg)
			continue
		case 15:
			v := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			if v == 0 {
				pc = int(arg)
				continue
			}
		default:
			t.Fatalf("op %d", op)
		}
		pc++
	}
	t.Fatal("step limit")
}

func TestInitOnce(t *testing.T) {
	src := "PROGRAM P\nVAR count : DINT := 2; END_VAR\nVAR_OUTPUT y : DINT; END_VAR\ncount := count + 1;\ny := count;\nEND_PROGRAM\n"
	r := Compile(src)
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	pkg, err := (NSCBackend{}).Emit(r.IR)
	if err != nil {
		t.Fatal(err)
	}
	locals := make([]float64, 64)
	outs := make([]float64, 64)
	runVM(t, pkg, locals, outs)
	if outs[0] != 3 {
		t.Fatalf("scan1 y=%v", outs[0])
	}
	runVM(t, pkg, locals, outs)
	if outs[0] != 4 {
		t.Fatalf("scan2 y=%v", outs[0])
	}
}

func TestFBInstanceInit(t *testing.T) {
	fb := "FUNCTION_BLOCK FBC\nVAR_OUTPUT q : DINT; END_VAR\nVAR count : DINT := 5; END_VAR\nq := count;\nEND_FUNCTION_BLOCK\n"
	pr := "PROGRAM P\nVAR fb : FBC; END_VAR\nVAR_OUTPUT y : DINT; END_VAR\nfb();\ny := fb.q;\nEND_PROGRAM\n"
	rs, ds := CompileUnit([]string{fb, pr})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	pkg, err := (NSCBackend{}).Emit(rs[1].IR)
	if err != nil {
		t.Fatal(err)
	}
	locals := make([]float64, 64)
	outs := make([]float64, 64)
	runVM(t, pkg, locals, outs)
	if outs[0] != 5 {
		t.Fatalf("y=%v", outs[0])
	}
}
