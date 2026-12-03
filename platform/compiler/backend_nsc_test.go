package compiler

import (
	"encoding/binary"
	"hash/crc32"
	"math"
	"testing"
)

func TestEncodeNSC(t *testing.T) {
	r := Compile("PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	b, err := (NSCBackend{}).Emit(r.IR)
	if err != nil {
		t.Fatal(err)
	}
	if string(b[:4]) != "NSB1" {
		t.Fatal("magic")
	}
	in := binary.LittleEndian.Uint32(b[8:12])
	out := binary.LittleEndian.Uint32(b[12:16])
	n := binary.LittleEndian.Uint32(b[16:20])
	payload := binary.LittleEndian.Uint32(b[20:24])
	if in != 1 || out != 1 || n == 0 || int(payload) <= int(n)*16 {
		t.Fatalf("header in=%d out=%d n=%d payload=%d", in, out, n, payload)
	}
	if v := binary.LittleEndian.Uint16(b[4:6]); v != 3 {
		t.Fatalf("version=%d", v)
	}
	if crc32.ChecksumIEEE(b[nscHeaderSize:]) != binary.LittleEndian.Uint32(b[24:28]) {
		t.Fatal("crc")
	}
	// 简易 VM：执行并检查 y = x + 1
	inVals := map[uint32]float64{0: 41}
	locals := make([]float64, 64)
	outs := make([]float64, 64)
	stack := []float64{}
	pc := 0
	for steps := 0; steps < 1000; steps++ {
		off := nscHeaderSize + pc*16
		op := b[off]
		arg := binary.LittleEndian.Uint32(b[off+4 : off+8])
		imm := math.Float64frombits(binary.LittleEndian.Uint64(b[off+8 : off+16]))
		switch op {
		case 0:
			goto done
		case 1:
			stack = append(stack, imm)
		case 2:
			stack = append(stack, inVals[arg])
		case 3:
			v := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			outs[arg] = v
		case 6:
			bv := stack[len(stack)-1]
			av := stack[len(stack)-2]
			stack = stack[:len(stack)-2]
			stack = append(stack, av+bv)
		case 8:
			bv := stack[len(stack)-1]
			av := stack[len(stack)-2]
			stack = stack[:len(stack)-2]
			stack = append(stack, av*bv)
		case 14:
			pc = int(arg)
			continue
		default:
			t.Fatalf("unexpected op %d", op)
		}
		_ = locals
		pc++
	}
done:
	if len(outs) == 0 || outs[0] != 42 {
		t.Fatalf("y=%v", outs)
	}
}
