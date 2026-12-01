package server

import "testing"

func TestSyncVariables(t *testing.T) {
	s, err := Open(t.TempDir() + "/v.db")
	if err != nil {
		t.Fatal(err)
	}
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	pou, err := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST",
		Body: "PROGRAM Main\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x;\nEND_PROGRAM\n"})
	if err != nil {
		t.Fatal(err)
	}
	vars, err := s.ListVariables(pou.ID)
	if err != nil || len(vars) != 2 {
		t.Fatalf("vars=%+v err=%v", vars, err)
	}
	syms, err := s.ListSymbols(p.ID)
	if err != nil || len(syms) < 3 {
		t.Fatalf("syms=%+v err=%v", syms, err)
	}
}
