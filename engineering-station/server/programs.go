package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"time"
)

type Bindings struct {
	Inputs  []string `json:"inputs"`
	Outputs []string `json:"outputs"`
}

type Program struct {
	ID           string    `json:"id"`
	Name         string    `json:"name"`
	Checksum     string    `json:"checksum"`
	Size         int       `json:"size"`
	InputCount   int       `json:"inputCount"`
	OutputCount  int       `json:"outputCount"`
	LocalCount   int       `json:"localCount"`
	InstrCount   int       `json:"instrCount"`
	State        string    `json:"state"`
	ControllerID string    `json:"controllerId,omitempty"`
	CreatedAt    string    `json:"createdAt"`
	ActivatedAt  string    `json:"activatedAt,omitempty"`
	CreatedBy    string    `json:"createdBy,omitempty"`
	Note         string    `json:"note,omitempty"`
	Bindings     *Bindings `json:"bindings,omitempty"`
}

type store struct {
	Programs []*Program `json:"programs"`
	Active   string     `json:"active"`
	Previous string     `json:"previous"`
}

var (
	storeMu  sync.Mutex
	theStore = store{Programs: []*Program{}}
)

func dataPath() string {
	if p := os.Getenv("NEXUS_PROGRAMS_PATH"); p != "" {
		return p
	}
	return "ctrl-programs.json"
}

func loadStore() error {
	data, err := os.ReadFile(dataPath())
	if err != nil {
		if os.IsNotExist(err) {
			return nil
		}
		return err
	}
	return json.Unmarshal(data, &theStore)
}

func saveStore() error {
	data, err := json.MarshalIndent(theStore, "", "  ")
	if err != nil {
		return err
	}
	path := dataPath()
	tmp := path + ".tmp"
	if err := os.WriteFile(tmp, data, 0o644); err != nil {
		return err
	}
	return os.Rename(tmp, path)
}

func findProgram(id string) *Program {
	for _, p := range theStore.Programs {
		if p.ID == id {
			return p
		}
	}
	return nil
}

func listPrograms(w http.ResponseWriter, _ *http.Request) {
	storeMu.Lock()
	defer storeMu.Unlock()
	writeJSON(w, 200, map[string]any{
		"data": map[string]any{
			"programs": theStore.Programs,
			"active":   theStore.Active,
			"previous": theStore.Previous,
		},
		"etag": `"` + theStore.Active + `"`,
	})
}

func getProgram(w http.ResponseWriter, r *http.Request) {
	storeMu.Lock()
	defer storeMu.Unlock()
	p := findProgram(r.PathValue("id"))
	if p == nil {
		writeErr(w, 404, "E_NOT_FOUND", "program not found")
		return
	}
	writeJSON(w, 200, p)
}

func uploadProgram(w http.ResponseWriter, r *http.Request) {
	if err := r.ParseMultipartForm(4 << 20); err != nil {
		writeErr(w, 400, "E_PACKAGE", "invalid multipart")
		return
	}
	f, _, err := r.FormFile("package")
	if err != nil {
		writeErr(w, 400, "E_PACKAGE", "package required")
		return
	}
	defer f.Close()
	pkg, err := io.ReadAll(io.LimitReader(f, 1<<20))
	if err != nil {
		writeErr(w, 400, "E_PACKAGE", "read package")
		return
	}
	sum := sha256.Sum256(pkg)

	body, status, err := ctrlPost("/ctrl/program/load", pkg, "application/octet-stream")
	if err != nil {
		writeErr(w, 502, "E_CTRL", err.Error())
		return
	}
	if status != 200 {
		writeErr(w, 400, "E_PACKAGE", strings.TrimSpace(string(body)))
		return
	}
	var loaded struct {
		ID     int `json:"id"`
		Input  int `json:"input"`
		Output int `json:"output"`
		Local  int `json:"local"`
		Instr  int `json:"instr"`
	}
	_ = json.Unmarshal(body, &loaded)

	storeMu.Lock()
	defer storeMu.Unlock()
	id := fmt.Sprintf("prg-%d-%04d", time.Now().Unix(), len(theStore.Programs)+1)
	p := &Program{
		ID: id, Name: r.FormValue("name"), Note: r.FormValue("note"),
		Checksum: hex.EncodeToString(sum[:]), Size: len(pkg),
		InputCount: loaded.Input, OutputCount: loaded.Output, LocalCount: loaded.Local,
		InstrCount: loaded.Instr, State: "uploaded",
		ControllerID: strconv.Itoa(loaded.ID), CreatedAt: time.Now().Format(time.RFC3339),
	}
	if p.Name == "" {
		p.Name = id
	}
	theStore.Programs = append(theStore.Programs, p)
	_ = saveStore()
	writeJSON(w, 201, p)
}

func deleteProgram(w http.ResponseWriter, r *http.Request) {
	storeMu.Lock()
	defer storeMu.Unlock()
	id := r.PathValue("id")
	for i, p := range theStore.Programs {
		if p.ID != id {
			continue
		}
		if p.State == "active" || p.State == "previous" {
			writeErr(w, 409, "E_STATE", "不能删除活动/上一版本程序")
			return
		}
		theStore.Programs = append(theStore.Programs[:i], theStore.Programs[i+1:]...)
		_ = saveStore()
		writeJSON(w, 200, map[string]bool{"ok": true})
		return
	}
	writeErr(w, 404, "E_NOT_FOUND", "program not found")
}

func activateProgram(w http.ResponseWriter, r *http.Request) {
	var in struct {
		ID string `json:"id"`
	}
	_ = json.NewDecoder(r.Body).Decode(&in)
	storeMu.Lock()
	defer storeMu.Unlock()
	p := findProgram(in.ID)
	if p == nil {
		writeErr(w, 404, "E_NOT_FOUND", "program not found")
		return
	}
	if p.Bindings != nil {
		body, _ := json.Marshal(map[string]any{"id": p.ControllerID, "inputs": p.Bindings.Inputs, "outputs": p.Bindings.Outputs})
		if b, st, err := ctrlPost("/ctrl/program/bindings", body, "application/json"); err != nil || st != 200 {
			writeErr(w, 409, "E_BINDING", strings.TrimSpace(string(b)))
			return
		}
	}
	body, _ := json.Marshal(map[string]any{"id": p.ControllerID})
	if b, st, err := ctrlPost("/ctrl/program/activate", body, "application/json"); err != nil || st != 200 {
		writeErr(w, 409, "E_CTRL", strings.TrimSpace(string(b)))
		return
	}
	for _, x := range theStore.Programs {
		if x.State == "active" {
			x.State = "previous"
		}
	}
	p.State = "active"
	p.ActivatedAt = time.Now().Format(time.RFC3339)
	theStore.Active = p.ID
	_ = saveStore()
	writeJSON(w, 200, map[string]any{"active": p.ID, "previous": theStore.Previous, "activatedAt": p.ActivatedAt})
}

func rollbackProgram(w http.ResponseWriter, _ *http.Request) {
	b, st, err := ctrlPost("/ctrl/program/rollback", []byte("{}"), "application/json")
	if err != nil || st != 200 {
		writeErr(w, 409, "E_CTRL", strings.TrimSpace(string(b)))
		return
	}
	storeMu.Lock()
	defer storeMu.Unlock()
	var stt struct {
		Active int `json:"active"`
	}
	_ = json.Unmarshal(b, &stt)
	activeID := strconv.Itoa(stt.Active)
	var prev string
	for _, p := range theStore.Programs {
		if p.ControllerID != activeID {
			continue
		}
		if p.State == "active" {
			prev = p.ID
		}
		p.State = "active"
		theStore.Active = p.ID
	}
	theStore.Previous = prev
	_ = saveStore()
	writeJSON(w, 200, map[string]any{"active": theStore.Active, "previous": theStore.Previous})
}

func setBindings(w http.ResponseWriter, r *http.Request) {
	var in Bindings
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_BINDING", "invalid json")
		return
	}
	storeMu.Lock()
	defer storeMu.Unlock()
	p := findProgram(r.PathValue("id"))
	if p == nil {
		writeErr(w, 404, "E_NOT_FOUND", "program not found")
		return
	}
	if len(in.Inputs) != p.InputCount || len(in.Outputs) != p.OutputCount {
		writeErr(w, 400, "E_BINDING", "binding size mismatch")
		return
	}
	if p.State == "active" {
		body, _ := json.Marshal(map[string]any{"id": p.ControllerID, "inputs": in.Inputs, "outputs": in.Outputs})
		if b, st, err := ctrlPost("/ctrl/program/bindings", body, "application/json"); err != nil || st != 200 {
			writeErr(w, 409, "E_BINDING", strings.TrimSpace(string(b)))
			return
		}
	}
	p.Bindings = &in
	_ = saveStore()
	writeJSON(w, 200, p)
}

func getReconcile(w http.ResponseWriter, _ *http.Request) {
	b, st, err := ctrlGet("/ctrl/program/state")
	if err != nil || st != 200 {
		writeErr(w, 502, "E_CTRL", "controller unreachable")
		return
	}
	var state struct {
		Active   int `json:"active"`
		Previous int `json:"previous"`
	}
	_ = json.Unmarshal(b, &state)
	storeMu.Lock()
	activeID := ""
	for _, p := range theStore.Programs {
		if p.State == "active" {
			activeID = p.ControllerID
		}
	}
	storeMu.Unlock()
	writeJSON(w, 200, map[string]any{
		"inSync":     state.Active != 0 && activeID == strconv.Itoa(state.Active),
		"local":      map[string]string{"id": theStore.Active, "controllerId": activeID},
		"controller": map[string]any{"active": state.Active, "previous": state.Previous},
	})
}

func ctrlPost(path string, body []byte, contentType string) ([]byte, int, error) {
	req, err := http.NewRequest(http.MethodPost, ctrlURL+path, bytes.NewReader(body))
	if err != nil {
		return nil, 0, err
	}
	req.Header.Set("Content-Type", contentType)
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return nil, 0, err
	}
	defer resp.Body.Close()
	data, _ := io.ReadAll(resp.Body)
	return data, resp.StatusCode, nil
}

func ctrlGet(path string) ([]byte, int, error) {
	resp, err := http.Get(ctrlURL + path)
	if err != nil {
		return nil, 0, err
	}
	defer resp.Body.Close()
	data, _ := io.ReadAll(resp.Body)
	return data, resp.StatusCode, nil
}

func getIO(w http.ResponseWriter, _ *http.Request) {
	s, err := readCtrlIo(modbusAddr)
	if err != nil {
		writeErr(w, 502, "E_IO", err.Error())
		return
	}
	writeJSON(w, 200, s)
}

var _ = filepath.Join
