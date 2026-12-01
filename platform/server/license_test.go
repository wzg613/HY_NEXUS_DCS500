package server

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"
)

func TestLicenseActivateEnforceTransfer(t *testing.T) {
	pub, priv, _ := ed25519.GenerateKey(rand.Reader)
	os.Setenv("NEXUS_LICENSE_PUB", hex.EncodeToString(pub))
	defer os.Unsetenv("NEXUS_LICENSE_PUB")
	path := filepath.Join(t.TempDir(), "license.json")
	os.Setenv("NEXUS_LICENSE_FILE", path)
	defer os.Unsetenv("NEXUS_LICENSE_FILE")
	os.Unsetenv("NEXUS_ENFORCE_LICENSE")

	lic := License{Customer: "ACME", Limits: LicenseLimits{MaxProjects: 1}}
	payload, _ := json.Marshal(licensePayload{Customer: lic.Customer, Features: lic.Features, Limits: lic.Limits})
	lic.Signature = hex.EncodeToString(ed25519.Sign(priv, payload))

	s, _ := Open(filepath.Join(t.TempDir(), "l.db"))
	defer s.Close()
	h := NewAPI(s).Handler()

	body, _ := json.Marshal(lic)
	req := httptest.NewRequest("POST", "/api/v1/license/activate", bytes.NewReader(body))
	w := httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("activate %d %s", w.Code, w.Body.String())
	}

	req = httptest.NewRequest("GET", "/api/v1/license", nil)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	var got License
	_ = json.Unmarshal(w.Body.Bytes(), &got)
	if got.Status != "valid" {
		t.Fatalf("status %s", got.Status)
	}

	for i := 0; i < 2; i++ {
		req = httptest.NewRequest("POST", "/api/v1/projects", bytes.NewReader([]byte(`{"name":"p"}`)))
		w = httptest.NewRecorder()
		h.ServeHTTP(w, req)
		if i == 0 && w.Code != 201 {
			t.Fatalf("first %d", w.Code)
		}
		if i == 1 && w.Code != 403 {
			t.Fatalf("second %d %s", w.Code, w.Body.String())
		}
	}

	req = httptest.NewRequest("POST", "/api/v1/license/transfer", nil)
	w = httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("transfer %d", w.Code)
	}
	if _, err := os.Stat(path + ".transferred"); err != nil {
		t.Fatalf("transferred file missing")
	}
}
