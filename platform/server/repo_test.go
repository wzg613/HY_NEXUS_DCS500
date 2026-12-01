package server

import "testing"

func TestProjectAndPou(t *testing.T) {
	s, err := Open(t.TempDir() + "/test.db")
	if err != nil {
		t.Fatal(err)
	}
	defer s.Close()

	p, err := s.CreateProject(Project{Name: "demo"})
	if err != nil {
		t.Fatal(err)
	}
	if p.ID == "" {
		t.Fatal("no id")
	}
	got, err := s.GetProject(p.ID)
	if err != nil || got.Name != "demo" {
		t.Fatalf("get: %+v %v", got, err)
	}

	if _, err := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST", Body: "y := x;"}); err != nil {
		t.Fatal(err)
	}
	list, err := s.ListPous(p.ID)
	if err != nil || len(list) != 1 || list[0].Name != "Main" {
		t.Fatalf("list: %+v %v", list, err)
	}
}
