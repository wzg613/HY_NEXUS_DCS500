package compiler

import "testing"

func TestEvalConst(t *testing.T) {
	cases := map[string]float64{"1+2": 3, "2*3+1": 7, "(1+2)*3": 9, "TRUE": 1, "-2+5": 3, "10/4": 2.5}
	for s, want := range cases {
		got, err := EvalConst(s)
		if err != nil || got != want {
			t.Fatalf("%s: %v %v", s, got, err)
		}
	}
}
