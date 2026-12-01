package server

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"testing"
)

func TestCompileEndpoint(t *testing.T) {
	s, err := Open(t.TempDir() + "/c.db")
	if err != nil {
		t.Fatal(err)
	}
	defer s.Close()
	h := NewAPI(s).Handler()

	src := "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := x + 1.0;\nEND_PROGRAM\n"
	body, _ := json.Marshal(map[string]any{"sources": []string{src}})
	req := httptest.NewRequest("POST", "/api/v1/compile", bytes.NewReader(body))
	w := httptest.NewRecorder()
	h.ServeHTTP(w, req)
	if w.Code != 200 {
		t.Fatalf("%d %s", w.Code, w.Body.String())
	}
	var out struct {
		OK      bool `json:"ok"`
		Results []struct {
			Name    string `json:"name"`
			IRCount int    `json:"irCount"`
			Package string `json:"package"`
		} `json:"results"`
	}
	_ = json.Unmarshal(w.Body.Bytes(), &out)
	if !out.OK || len(out.Results) != 1 || out.Results[0].IRCount == 0 || out.Results[0].Package == "" {
		t.Fatalf("%+v", out)
	}
}
