package server

import (
	"bytes"
	"net/http/httptest"
	"testing"
)

func TestIncrementalCompileSelected(t *testing.T) {
	s, _ := Open(t.TempDir() + "/inc.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	_, _ = s.CreatePou(Pou{ProjectID: p.ID, Name: "A", Kind: "PROGRAM", Language: "ST", Body: "PROGRAM A\nVAR_OUTPUT y : BOOL; END_VAR\ny := TRUE;\nEND_PROGRAM\n"})
	b, _ := s.CreatePou(Pou{ProjectID: p.ID, Name: "B", Kind: "PROGRAM", Language: "ST", Body: "PROGRAM B\nVAR_OUTPUT y : BOOL; END_VAR\ny := FALSE;\nEND_PROGRAM\n"})
	h := NewAPI(s).Handler()
	compile := func() *httptest.ResponseRecorder {
		req := httptest.NewRequest("POST", "/api/v1/projects/"+p.ID+"/compile", bytes.NewReader([]byte("{}")))
		w := httptest.NewRecorder()
		h.ServeHTTP(w, req)
		return w
	}
	w1 := compile()
	if w1.Code != 200 || w1.Header().Get("X-Compile-Selected") != "2" {
		t.Fatalf("first %d sel=%s", w1.Code, w1.Header().Get("X-Compile-Selected"))
	}
	b.Body = "PROGRAM B\nVAR_OUTPUT y : BOOL; END_VAR\ny := TRUE;\nEND_PROGRAM\n"
	_, _ = s.UpdatePou(b)
	w2 := compile()
	if w2.Code != 200 || w2.Header().Get("X-Compile-Selected") != "1" {
		t.Fatalf("second %d sel=%s body=%s", w2.Code, w2.Header().Get("X-Compile-Selected"), w2.Body.String())
	}
}
