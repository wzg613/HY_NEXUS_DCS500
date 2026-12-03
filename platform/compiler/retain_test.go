package compiler

import (
	"encoding/binary"
	"testing"
)

func TestRetainMaskV3(t *testing.T) {
	r := Compile("PROGRAM P\nVAR r : DINT := 1; END_VAR\nVAR RETAIN k : DINT := 5; END_VAR\nr := r + 1;\nk := k + 1;\nEND_PROGRAM\n")
	if r.Diagnostics.HasErrors() {
		t.Fatalf("%v", r.Diagnostics)
	}
	pkg, err := (NSCBackend{}).Emit(r.IR)
	if err != nil {
		t.Fatal(err)
	}
	if v := binary.LittleEndian.Uint16(pkg[4:6]); v != 3 {
		t.Fatalf("version=%d", v)
	}
	locals := uint32(binary.LittleEndian.Uint16(pkg[6:8]))
	n := binary.LittleEndian.Uint32(pkg[16:20])
	payload := binary.LittleEndian.Uint32(pkg[20:24])
	maskBytes := int((locals + 7) / 8)
	mask := pkg[nscHeaderSize+int(n)*16 : nscHeaderSize+int(n)*16+maskBytes]
	if int(payload) <= int(n)*16+maskBytes {
		t.Fatalf("payload=%d code=%d mask=%d", payload, n*16, maskBytes)
	}
	if pkg[nscHeaderSize+int(n)*16+maskBytes] != 2 {
		t.Fatalf("var count=%d", pkg[nscHeaderSize+int(n)*16+maskBytes])
	}
	// local0=r 不保留, local1=k 保留, local2=init_done 保留
	if mask[0]&1 != 0 {
		t.Fatal("r should not be retained")
	}
	if mask[0]&2 == 0 {
		t.Fatal("k should be retained")
	}
	if mask[0]&4 == 0 {
		t.Fatal("init flag should be retained")
	}
}
