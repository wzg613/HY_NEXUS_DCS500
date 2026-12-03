package server

import (
	"bytes"
	"net/http/httptest"
	"testing"
)

func TestCompileCache(t *testing.T) {
	s, _ := Open(t.TempDir() + "/c.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	pou, _ := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST",
		Body: "PROGRAM Main\nVAR_OUTPUT y : BOOL; END_VAR\ny := TRUE;\nEND_PROGRAM\n"})
	h := NewAPI(s).Handler()
	callURL := func(url string) *httptest.ResponseRecorder {
		req := httptest.NewRequest("POST", url, bytes.NewReader([]byte("{}")))
		w := httptest.NewRecorder()
		h.ServeHTTP(w, req)
		return w
	}
	call := func() *httptest.ResponseRecorder { return callURL("/api/v1/projects/" + p.ID + "/compile") }
	w1 := call()
	if w1.Code != 200 || w1.Header().Get("X-Compile-Cache") != "miss" {
		t.Fatalf("first %d %s", w1.Code, w1.Header().Get("X-Compile-Cache"))
	}
	w2 := call()
	if w2.Header().Get("X-Compile-Cache") != "hit" {
		t.Fatalf("second %s", w2.Header().Get("X-Compile-Cache"))
	}
	pou.Body = "PROGRAM Main\nVAR_OUTPUT y : BOOL; END_VAR\ny := FALSE;\nEND_PROGRAM\n"
	_, _ = s.UpdatePou(pou)
	w3 := call()
	if w3.Header().Get("X-Compile-Cache") != "miss" {
		t.Fatalf("third %s", w3.Header().Get("X-Compile-Cache"))
	}
}
