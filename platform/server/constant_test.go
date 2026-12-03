package server

import "testing"

func TestVariableConstant(t *testing.T) {
	s, _ := Open(t.TempDir() + "/const.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	pou, _ := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST",
		Body: "PROGRAM Main\nVAR\nEND_VAR\nEND_PROGRAM\n"})
	_, list, err := s.UpdateVariables(pou.ID, []Variable{{Name: "K", Type: "INT", Scope: "VAR", Constant: true}})
	if err != nil {
		t.Fatal(err)
	}
	if len(list) != 1 || !list[0].Constant {
		t.Fatalf("%+v", list)
	}
}
