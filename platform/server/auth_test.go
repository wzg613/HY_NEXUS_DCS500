package server

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"os"
	"testing"
)

func TestAuthLoginLogout(t *testing.T) {
	os.Setenv("NEXUS_AUTH", "1")
	os.Setenv("NEXUS_TOKEN_TTL", "60")
	defer os.Unsetenv("NEXUS_AUTH")
	s, _ := Open(t.TempDir() + "/a.db")
	defer s.Close()
	h := NewAPI(s).Handler()

	body, _ := json.Marshal(map[string]string{"username": "admin", "password": "Nexus@Scada2026"})
	req := httptest.NewRequest("POST", "/api/v1/login", bytes.NewReader(body))
	w := httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("login %d %s", w.Code, w.Body.String())
	}
	var lr struct {
		Token string `json:"token"`
	}
	_ = json.Unmarshal(w.Body.Bytes(), &lr)

	req = httptest.NewRequest("GET", "/api/v1/projects", nil)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 401 {
		t.Fatalf("no token %d", w.Code)
	}

	req = httptest.NewRequest("GET", "/api/v1/projects", nil)
	req.Header.Set("Authorization", "Bearer "+lr.Token)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("token %d", w.Code)
	}

	req = httptest.NewRequest("POST", "/api/v1/logout", nil)
	req.Header.Set("Authorization", "Bearer "+lr.Token)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	req = httptest.NewRequest("GET", "/api/v1/projects", nil)
	req.Header.Set("Authorization", "Bearer "+lr.Token)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 401 {
		t.Fatalf("after logout %d", w.Code)
	}
}
