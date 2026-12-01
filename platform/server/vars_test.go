package server

import "testing"

func TestRewriteAndReferences(t *testing.T) {
	body := "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0;\nEND_PROGRAM\n"
	out := rewriteBody(body, []Variable{
		{Name: "a", Type: "BOOL", Scope: "VAR_INPUT"},
		{Name: "b", Type: "REAL", Scope: "VAR_OUTPUT"},
	})
	if !contains(out, "VAR_INPUT") || !contains(out, "a : BOOL") || contains(out, "x : REAL") {
		t.Fatalf("%s", out)
	}
	s, _ := Open(t.TempDir() + "/r.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	pou, err := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST", Body: body})
	if err != nil {
		t.Fatal(err)
	}
	refs, err := s.References(p.ID, "x")
	if err != nil || len(refs) == 0 {
		t.Fatalf("refs=%+v %v", refs, err)
	}
	if _, _, err := s.UpdateVariables(pou.ID, []Variable{{Name: "x", Type: "REAL", Scope: "VAR_INPUT"}, {Name: "y", Type: "REAL", Scope: "VAR_OUTPUT"}}); err != nil {
		t.Fatal(err)
	}
}

func contains(s, sub string) bool {
	return len(s) >= len(sub) && (func() bool {
		for i := 0; i+len(sub) <= len(s); i++ {
			if s[i:i+len(sub)] == sub {
				return true
			}
		}
		return false
	})()
}
