package server

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"testing"
)

func TestExportImport(t *testing.T) {
	s, _ := Open(t.TempDir() + "/e.db")
	defer s.Close()
	h := NewAPI(s).Handler()
	p, _ := s.CreateProject(Project{Name: "src"})
	pou, _ := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST",
		Body: "PROGRAM Main\nVAR_INPUT x : REAL := 1.0; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x;\nEND_PROGRAM\n"})
	_ = pou

	req := httptest.NewRequest("GET", "/api/v1/projects/"+p.ID+"/export", nil)
	w := httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("export %d", w.Code)
	}
	var exp ProjectExport
	_ = json.Unmarshal(w.Body.Bytes(), &exp)
	if len(exp.Pous) != 1 || len(exp.Variables) != 2 {
		t.Fatalf("%+v", exp)
	}

	body, _ := json.Marshal(exp)
	req = httptest.NewRequest("POST", "/api/v1/projects/import", bytes.NewReader(body))
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 201 {
		t.Fatalf("import %d %s", w.Code, w.Body.String())
	}
}
