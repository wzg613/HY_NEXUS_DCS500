// Nexus DCS 工程站轻量后端：程序库/编译/下载/绑定/在线值。
// 不依赖 NexusScada；控制器侧通过 8099(HTTP) + 1502(Modbus) 访问。
package main

import (
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"log"
	"net/http"
	"os"
	"strings"
	"sync"
)

type ctxUser struct{ Role string }

var (
	authMu     sync.Mutex
	tokens     = map[string]string{}
	httpAddr   = env("NEXUS_HTTP_ADDR", ":8085")
	ctrlURL    = env("NEXUS_CTRL_URL", "http://127.0.0.1:8099")
	modbusAddr = env("NEXUS_CTRL_MODBUS", "127.0.0.1:1502")
	stcPath    = env("NEXUS_STC", "nexus-stc")
	adminUser  = env("NEXUS_ADMIN_USER", "admin")
	adminPass  = env("NEXUS_ADMIN_PASS", "Nexus@Scada2026")
)

func env(k, d string) string {
	if v := os.Getenv(k); v != "" {
		return v
	}
	return d
}

type handler func(http.ResponseWriter, *http.Request)

func auth(h handler) handler {
	return func(w http.ResponseWriter, r *http.Request) {
		if os.Getenv("NEXUS_AUTH_DISABLED") == "1" {
			h(w, r)
			return
		}
		tok := strings.TrimPrefix(r.Header.Get("Authorization"), "Bearer ")
		authMu.Lock()
		role, ok := tokens[tok]
		authMu.Unlock()
		if !ok {
			writeErr(w, http.StatusUnauthorized, "E_AUTH", "unauthorized")
			return
		}
		r.Header.Set("X-Role", role)
		h(w, r)
	}
}

func cors(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Access-Control-Allow-Origin", "*")
		w.Header().Set("Access-Control-Allow-Headers", "Authorization,Content-Type,If-Match")
		w.Header().Set("Access-Control-Allow-Methods", "GET,POST,PUT,DELETE,OPTIONS")
		if r.Method == http.MethodOptions {
			w.WriteHeader(http.StatusNoContent)
			return
		}
		next.ServeHTTP(w, r)
	})
}

func login(w http.ResponseWriter, r *http.Request) {
	var in struct{ Username, Password string }
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_LOGIN", "invalid json")
		return
	}
	if in.Username != adminUser || in.Password != adminPass {
		writeErr(w, 401, "E_LOGIN", "用户名或密码错误")
		return
	}
	buf := make([]byte, 24)
	_, _ = rand.Read(buf)
	tok := hex.EncodeToString(buf)
	authMu.Lock()
	tokens[tok] = "admin"
	authMu.Unlock()
	writeJSON(w, 200, map[string]any{"token": tok, "role": "admin"})
}

func main() {
	if err := loadStore(); err != nil {
		log.Fatalf("store: %v", err)
	}
	mux := http.NewServeMux()
	mux.HandleFunc("POST /api/v1/auth/login", login)
	mux.HandleFunc("GET /api/v1/ctrl/programs", auth(listPrograms))
	mux.HandleFunc("POST /api/v1/ctrl/programs", auth(uploadProgram))
	mux.HandleFunc("GET /api/v1/ctrl/programs/{id}", auth(getProgram))
	mux.HandleFunc("DELETE /api/v1/ctrl/programs/{id}", auth(deleteProgram))
	mux.HandleFunc("POST /api/v1/ctrl/programs/activate", auth(activateProgram))
	mux.HandleFunc("POST /api/v1/ctrl/programs/rollback", auth(rollbackProgram))
	mux.HandleFunc("PUT /api/v1/ctrl/programs/{id}/bindings", auth(setBindings))
	mux.HandleFunc("POST /api/v1/ctrl/compile", auth(compileST))
	mux.HandleFunc("POST /api/v1/ctrl/fbd/compile", auth(compileFBD))
	mux.HandleFunc("GET /api/v1/ctrl/io", auth(getIO))
	mux.HandleFunc("GET /api/v1/ctrl/reconcile", auth(getReconcile))
	mux.HandleFunc("GET /healthz", func(w http.ResponseWriter, _ *http.Request) {
		writeJSON(w, 200, map[string]string{"status": "ok"})
	})
	log.Printf("nexus engineering server on %s (ctrl=%s modbus=%s)", httpAddr, ctrlURL, modbusAddr)
	log.Fatal(http.ListenAndServe(httpAddr, cors(mux)))
}

func writeJSON(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(v)
}

func writeErr(w http.ResponseWriter, status int, code, msg string) {
	writeJSON(w, status, map[string]any{"error": map[string]string{"code": code, "message": msg}})
}
