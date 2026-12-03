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
		case 8:
			b := stack[len(stack)-1]
			a := stack[len(stack)-2]
			stack = stack[:len(stack)-2]
			stack = append(stack, a*b)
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

func TestInitSplitReload(t *testing.T) {
	src := "PROGRAM P\nVAR r : DINT := 1; END_VAR\nVAR RETAIN k : DINT := 5; END_VAR\nVAR_OUTPUT y : DINT; END_VAR\nr := r + 1;\nk := k + 1;\ny := k * 1000 + r;\nEND_PROGRAM\n"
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
	if outs[0] != 6002 {
		t.Fatalf("first y=%v", outs[0])
	}
	// 模拟重启：保留 Retain 标志与 k，非 Retain 标志清零
	locals = make([]float64, 64)
	locals[1] = 42 // k
	locals[2] = 1  // init_retain_done
	locals[3] = 0  // init_nonretain_done
	runVM(t, pkg, locals, outs)
	if outs[0] != 43002 {
		t.Fatalf("reload y=%v", outs[0])
	}
}

func TestFBRetainMask(t *testing.T) {
	fb := "FUNCTION_BLOCK FBR\nVAR RETAIN k : DINT := 5; END_VAR\nVAR_OUTPUT q : DINT; END_VAR\nq := k;\nEND_FUNCTION_BLOCK\n"
	pr := "PROGRAM P\nVAR fb : FBR; END_VAR\nVAR_OUTPUT y : DINT; END_VAR\nfb();\ny := fb.q;\nEND_PROGRAM\n"
	rs, ds := CompileUnit([]string{fb, pr})
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
	pkg, err := (NSCBackend{}).Emit(rs[1].IR)
	if err != nil {
		t.Fatal(err)
	}
	if v := binary.LittleEndian.Uint16(pkg[4:6]); v != 3 {
		t.Fatalf("version=%d", v)
	}
	locals := uint32(binary.LittleEndian.Uint16(pkg[6:8]))
	n := binary.LittleEndian.Uint32(pkg[16:20])
	mask := pkg[nscHeaderSize+int(n)*16 : nscHeaderSize+int(n)*16+int((locals+7)/8)]
	found := false
	for _, b := range mask {
		if b != 0 {
			found = true
		}
	}
	if !found {
		t.Fatalf("empty mask locals=%d", locals)
	}
}
