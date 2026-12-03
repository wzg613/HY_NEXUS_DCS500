package server

import (
	"strings"
	"testing"

	"nexus-dcs/compiler"
)

func TestFbdToSTCompile(t *testing.T) {
	doc := `{"version":2,"id":"Main","name":"Main","cycleMs":100,"variables":[{"name":"x","dir":"input","dataType":"Bool"},{"name":"y","dir":"output","dataType":"Bool"}],"blocks":[{"id":"b1","type":"AND","params":{}}],"wires":[{"from":"x","to":"b1.IN1"},{"from":"x","to":"b1.IN2"},{"from":"b1.Out","to":"y"}]}`
	st, _, err := FbdToST([]byte(doc))
	if err != nil {
		t.Fatalf("convert: %v", err)
	}
	if !strings.Contains(st, "PROGRAM MAIN") {
		t.Fatalf("st=%s", st)
	}
	_, ds := compiler.CompileProjectWithModel([]compiler.Source{{Body: st}}, nil, nil)
	if ds.HasErrors() {
		t.Fatalf("%v", ds)
	}
}
