package server

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"testing"
)

func TestAPIProjectsAndPous(t *testing.T) {
	s, err := Open(t.TempDir() + "/api.db")
	if err != nil {
		t.Fatal(err)
	}
	defer s.Close()
	h := NewAPI(s).Handler()

	body, _ := json.Marshal(Project{Name: "demo"})
	req := httptest.NewRequest("POST", "/api/v1/projects", bytes.NewReader(body))
	w := httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 201 {
		t.Fatalf("create: %d %s", w.Code, w.Body.String())
	}
	var p Project
	_ = json.Unmarshal(w.Body.Bytes(), &p)

	pou, _ := json.Marshal(Pou{Name: "Main", Kind: "PROGRAM", Language: "ST", Body: "x := 1;"})
	req = httptest.NewRequest("POST", "/api/v1/projects/"+p.ID+"/pous", bytes.NewReader(pou))
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 201 {
		t.Fatalf("pou: %d %s", w.Code, w.Body.String())
	}

	req = httptest.NewRequest("GET", "/api/v1/projects/"+p.ID+"/pous", nil)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("list: %d", w.Code)
	}
}
