package server

import (
	"bytes"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"testing"
)

func TestDownloadFailureAudited(t *testing.T) {
	s, _ := Open(t.TempDir() + "/fail.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	_, _ = s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST",
		Body: "PROGRAM Main\nVAR_OUTPUT y : BOOL; END_VAR\ny := TRUE;\nEND_PROGRAM\n"})
	ctrl := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.WriteHeader(400)
		_, _ = w.Write([]byte(`{"error":{"code":"E_PACKAGE","message":"mock"}}`))
	}))
	defer ctrl.Close()
	t.Setenv("NEXUS_CTRL_URL", ctrl.URL)
	h := NewAPI(s).Handler()
	req := httptest.NewRequest("POST", "/api/v1/projects/"+p.ID+"/download", bytes.NewReader([]byte("{}")))
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code != 400 {
		t.Fatalf("status=%d body=%s", rec.Code, rec.Body.String())
	}
	ev, _ := s.ListEvents(p.ID, 10)
	found := false
	for _, e := range ev {
		if e.Kind == "download" && e.Severity == "error" {
			found = true
		}
	}
	if !found {
		t.Fatalf("no failure event: %+v", ev)
	}
}

func TestRollbackFailureAudited(t *testing.T) {
	s, _ := Open(t.TempDir() + "/rbfail.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	ctrl := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.WriteHeader(409)
		_, _ = w.Write([]byte(`{"error":{"code":"E_STORE","message":"no previous"}}`))
	}))
	defer ctrl.Close()
	t.Setenv("NEXUS_CTRL_URL", ctrl.URL)
	h := NewAPI(s).Handler()
	req := httptest.NewRequest("POST", "/api/v1/projects/"+p.ID+"/rollback", bytes.NewReader([]byte("{}")))
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code != 409 {
		t.Fatalf("status=%d", rec.Code)
	}
	var body map[string]any
	_ = json.Unmarshal(rec.Body.Bytes(), &body)
	ev, _ := s.ListEvents(p.ID, 10)
	found := false
	for _, e := range ev {
		if e.Kind == "rollback" && e.Severity == "error" {
			found = true
		}
	}
	if !found {
		t.Fatalf("no rollback error event: %+v", ev)
	}
}
