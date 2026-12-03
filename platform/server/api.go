package server

import (
	"encoding/json"
	"net/http"
	"sync"
	"time"
)

type API struct {
	store        *Store
	acq          *Acquirer
	started      time.Time
	compileMu    sync.Mutex
	compileCache map[string]compileCacheEntry
	pouCache     map[string]map[string]pouResultDTO
	pouSig       map[string]map[string]string
	pouGlobalSig map[string]string
}

func NewAPI(store *Store) *API {
	return &API{store: store, acq: NewAcquirer(store), started: time.Now(), compileCache: map[string]compileCacheEntry{}, pouCache: map[string]map[string]pouResultDTO{}, pouSig: map[string]map[string]string{}, pouGlobalSig: map[string]string{}}
}

func (a *API) Handler() http.Handler {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /api/v1/projects", a.listProjects)
	mux.HandleFunc("POST /api/v1/projects", a.createProject)
	mux.HandleFunc("GET /api/v1/projects/{id}", a.getProject)
	mux.HandleFunc("GET /api/v1/projects/{id}/pous", a.listPous)
	mux.HandleFunc("POST /api/v1/projects/{id}/pous", a.createPou)
	mux.HandleFunc("GET /api/v1/pous/{id}", a.getPou)
	mux.HandleFunc("PUT /api/v1/pous/{id}", a.updatePou)
	mux.HandleFunc("DELETE /api/v1/pous/{id}", a.deletePou)
	mux.HandleFunc("GET /api/v1/projects/{id}/tasks", a.listTasks)
	mux.HandleFunc("POST /api/v1/projects/{id}/tasks", a.createTask)
	mux.HandleFunc("PUT /api/v1/tasks/{id}", a.updateTask)
	mux.HandleFunc("DELETE /api/v1/tasks/{id}", a.deleteTask)
	mux.HandleFunc("GET /api/v1/projects/{id}/io-map", a.ioMap)
	mux.HandleFunc("GET /api/v1/projects/{id}/tags", a.listTags)
	mux.HandleFunc("POST /api/v1/projects/{id}/tags", a.createTag)
	mux.HandleFunc("PUT /api/v1/tags/{id}", a.updateTag)
	mux.HandleFunc("DELETE /api/v1/tags/{id}", a.deleteTag)
	mux.HandleFunc("GET /api/v1/pous/{id}/variables", a.listVariables)
	mux.HandleFunc("PUT /api/v1/pous/{id}/variables", a.updateVariables)
	mux.HandleFunc("GET /api/v1/projects/{id}/references", a.references)
	mux.HandleFunc("GET /api/v1/projects/{id}/search", a.searchProject)
	mux.HandleFunc("POST /api/v1/projects/{id}/rename", a.renameSymbol)
	mux.HandleFunc("GET /api/v1/projects/{id}/symbols", a.listSymbols)
	mux.HandleFunc("POST /api/v1/compile", a.compile)
	mux.HandleFunc("POST /api/v1/projects/{id}/compile", a.compileProject)
	mux.HandleFunc("POST /api/v1/projects/{id}/download", a.downloadProject)
	mux.HandleFunc("GET /api/v1/projects/{id}/online", a.onlineProject)
	mux.HandleFunc("GET /api/v1/projects/{id}/export", a.exportProject)
	mux.HandleFunc("POST /api/v1/projects/import", a.importProject)
	mux.HandleFunc("GET /api/v1/projects/{id}/devices", a.listDevices)
	mux.HandleFunc("POST /api/v1/projects/{id}/devices", a.createDevice)
	mux.HandleFunc("PUT /api/v1/devices/{id}", a.updateDevice)
	mux.HandleFunc("DELETE /api/v1/devices/{id}", a.deleteDevice)
	mux.HandleFunc("GET /api/v1/module-templates", a.moduleTemplates)
	mux.HandleFunc("GET /api/v1/projects/{id}/hardware-config", a.hardwareConfig)
	mux.HandleFunc("GET /api/v1/projects/{id}/events", a.listEvents)
	mux.HandleFunc("/api/v1/ctrl/vars", a.controllerVars)
	mux.HandleFunc("/api/v1/ctrl/debug", a.controllerDebug)
	mux.HandleFunc("/api/v1/ctrl/tasks", a.controllerTasksProxy)
	mux.HandleFunc("/api/v1/ctrl/tasks/", a.controllerTasksProxy)
	mux.HandleFunc("POST /api/v1/projects/{id}/tasks/{taskId}/download", a.downloadTask)
	mux.HandleFunc("POST /api/v1/projects/{id}/rollback", a.rollbackProject)
	mux.HandleFunc("GET /api/v1/devices/{id}/modules", a.listModules)
	mux.HandleFunc("POST /api/v1/devices/{id}/modules", a.createModule)
	mux.HandleFunc("PUT /api/v1/device-modules/{id}", a.updateModule)
	mux.HandleFunc("DELETE /api/v1/device-modules/{id}", a.deleteModule)
	mux.HandleFunc("GET /api/v1/devices/{id}/points", a.listPoints)
	mux.HandleFunc("POST /api/v1/devices/{id}/points", a.createPoint)
	mux.HandleFunc("PUT /api/v1/device-points/{id}", a.updatePoint)
	mux.HandleFunc("DELETE /api/v1/device-points/{id}", a.deletePoint)
	mux.HandleFunc("POST /api/v1/devices/{id}/test", a.testDevice)
	mux.HandleFunc("GET /api/v1/devices/{id}/values", a.deviceValues)
	mux.HandleFunc("GET /api/v1/devices/{id}/history", a.deviceHistory)
	mux.HandleFunc("POST /api/v1/devices/{id}/write", a.writePointValue)
	mux.HandleFunc("POST /api/v1/devices/{id}/force", a.forcePoint)
	mux.HandleFunc("POST /api/v1/devices/{id}/unforce", a.unforcePoint)
	mux.HandleFunc("GET /api/v1/projects/{id}/alarms", a.listAlarms)
	mux.HandleFunc("GET /api/v1/projects/{id}/alarm-events", a.listAlarmEvents)
	mux.HandleFunc("POST /api/v1/alarm-events/{id}/ack", a.ackAlarmEvent)
	mux.HandleFunc("POST /api/v1/projects/{id}/versions", a.saveVersion)
	mux.HandleFunc("GET /api/v1/projects/{id}/versions", a.listVersions)
	mux.HandleFunc("POST /api/v1/projects/{id}/versions/{vid}/restore", a.restoreVersion)
	mux.HandleFunc("GET /api/v1/projects/{id}/versions/{vid}/diff", a.diffVersion)
	mux.HandleFunc("GET /api/v1/settings", a.getSettings)
	mux.HandleFunc("PUT /api/v1/settings", a.putSettings)
	mux.HandleFunc("GET /api/v1/users", a.listUsers)
	mux.HandleFunc("POST /api/v1/users", a.createUser)
	mux.HandleFunc("DELETE /api/v1/users/{id}", a.deleteUser)
	mux.HandleFunc("GET /api/v1/projects/{id}/libraries", a.listLibraries)
	mux.HandleFunc("POST /api/v1/projects/{id}/libraries", a.createLibrary)
	mux.HandleFunc("DELETE /api/v1/libraries/{id}", a.deleteLibrary)
	mux.HandleFunc("POST /api/v1/login", a.login)
	mux.HandleFunc("POST /api/v1/logout", a.logout)
	mux.HandleFunc("POST /api/v1/refresh", a.refresh)
	mux.HandleFunc("GET /api/v1/license", a.licenseInfo)
	mux.HandleFunc("GET /api/v1/license/request", a.licenseRequest)
	mux.HandleFunc("POST /api/v1/license/activate", a.activateLicense)
	mux.HandleFunc("POST /api/v1/license/transfer", a.transferLicense)
	mux.HandleFunc("GET /api/v1/diagnostics", a.diagnostics)
	mux.HandleFunc("GET /healthz", func(w http.ResponseWriter, _ *http.Request) {
		writeJSON(w, 200, map[string]string{"status": "ok"})
	})
	return cors(a.wrapAuth(mux))
}

func writeJSON(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(v)
}

func writeErr(w http.ResponseWriter, status int, code, msg string) {
	writeJSON(w, status, map[string]any{"error": map[string]string{"code": code, "message": msg}})
}

func (a *API) listProjects(w http.ResponseWriter, _ *http.Request) {
	list, err := a.store.ListProjects()
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"projects": list})
}

func (a *API) createProject(w http.ResponseWriter, r *http.Request) {
	if err := a.checkLicense("project"); err != nil {
		writeErr(w, 403, "E_LICENSE", err.Error())
		return
	}
	var p Project
	if err := json.NewDecoder(r.Body).Decode(&p); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	out, err := a.store.CreateProject(p)
	if err != nil {
		writeErr(w, 400, "E_PROJECT", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) getProject(w http.ResponseWriter, r *http.Request) {
	p, err := a.store.GetProject(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	writeJSON(w, 200, p)
}

func (a *API) listPous(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListPous(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"pous": list})
}

func (a *API) createPou(w http.ResponseWriter, r *http.Request) {
	var p Pou
	if err := json.NewDecoder(r.Body).Decode(&p); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p.ProjectID = r.PathValue("id")
	if err := a.validatePou(p); err != nil {
		writeErr(w, 400, "E_POU", err.Error())
		return
	}
	out, err := a.store.CreatePou(p)
	if err != nil {
		writeErr(w, 400, "E_POU", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) updatePou(w http.ResponseWriter, r *http.Request) {
	var p Pou
	if err := json.NewDecoder(r.Body).Decode(&p); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p.ID = r.PathValue("id")
	if p.ProjectID == "" {
		if old, err := a.store.GetPou(p.ID); err == nil {
			p.ProjectID = old.ProjectID
		}
	}
	if err := a.validatePou(p); err != nil {
		writeErr(w, 400, "E_POU", err.Error())
		return
	}
	out, err := a.store.UpdatePou(p)
	if err != nil {
		writeErr(w, 400, "E_POU", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (a *API) deletePou(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeletePou(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}

func (a *API) listVariables(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListVariables(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"variables": list})
}

func (a *API) updateVariables(w http.ResponseWriter, r *http.Request) {
	var in struct {
		Variables []Variable `json:"variables"`
	}
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p, list, err := a.store.UpdateVariables(r.PathValue("id"), in.Variables)
	if err != nil {
		writeErr(w, 400, "E_VARS", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"pou": p, "variables": list})
}

func (a *API) references(w http.ResponseWriter, r *http.Request) {
	name := r.URL.Query().Get("name")
	if name == "" {
		writeErr(w, 400, "E_REF", "name required")
		return
	}
	list, err := a.store.References(r.PathValue("id"), name)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"references": list})
}

func (a *API) listSymbols(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListSymbols(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"symbols": list})
}

func (a *API) getPou(w http.ResponseWriter, r *http.Request) {
	p, err := a.store.GetPou(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "pou not found")
		return
	}
	writeJSON(w, 200, p)
}

func cors(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Access-Control-Allow-Origin", "*")
		w.Header().Set("Access-Control-Allow-Headers", "Content-Type,Authorization")
		w.Header().Set("Access-Control-Allow-Methods", "GET,POST,PUT,DELETE,OPTIONS")
		if r.Method == "OPTIONS" {
			w.WriteHeader(204)
			return
		}
		next.ServeHTTP(w, r)
	})
}

func (a *API) validatePou(p Pou) error {
	if p.Kind != "INSTANCE_DB" {
		return nil
	}
	if p.InstanceOf == "" {
		return errTag("instance DB requires instanceOf")
	}
	fb, err := a.store.GetPou(p.InstanceOf)
	if err != nil || fb.ProjectID != p.ProjectID || fb.Kind != "FUNCTION_BLOCK" {
		return errTag("instanceOf must be FUNCTION_BLOCK in project")
	}
	return nil
}
