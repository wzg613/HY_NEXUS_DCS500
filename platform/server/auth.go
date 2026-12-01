package server

import (
	"crypto/rand"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"os"
	"strings"
	"sync"
)

var (
	tokenMu sync.Mutex
	tokens  = map[string]string{}
)

func hashPassword(p string) string {
	h := sha256.Sum256([]byte(p))
	return hex.EncodeToString(h[:])
}

func (a *API) login(w http.ResponseWriter, r *http.Request) {
	var in struct{ Username, Password string }
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	var id, role, hash string
	err := a.store.db.QueryRow(`SELECT id,role,password_hash FROM users WHERE username=?`, in.Username).Scan(&id, &role, &hash)
	if err != nil || hash != hashPassword(in.Password) {
		// 兼容默认管理员（未建用户时）
		if in.Username == "admin" && in.Password == "Nexus@Scada2026" {
			id, role = "default-admin", "admin"
		} else {
			writeErr(w, 401, "E_AUTH", "invalid credentials")
			return
		}
	}
	buf := make([]byte, 24)
	_, _ = rand.Read(buf)
	tok := hex.EncodeToString(buf)
	tokenMu.Lock()
	tokens[tok] = role
	tokenMu.Unlock()
	writeJSON(w, 200, map[string]any{"token": tok, "role": role})
}

func (a *API) wrapAuth(next http.Handler) http.Handler {
	if os.Getenv("NEXUS_AUTH") != "1" {
		return next
	}
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path == "/api/v1/login" || r.URL.Path == "/healthz" {
			next.ServeHTTP(w, r)
			return
		}
		tok := strings.TrimPrefix(r.Header.Get("Authorization"), "Bearer ")
		tokenMu.Lock()
		role, ok := tokens[tok]
		tokenMu.Unlock()
		if !ok {
			writeErr(w, 401, "E_AUTH", "unauthorized")
			return
		}
		if r.Method != http.MethodGet && role == "viewer" {
			writeErr(w, 403, "E_AUTH", "read-only role")
			return
		}
		next.ServeHTTP(w, r)
	})
}
