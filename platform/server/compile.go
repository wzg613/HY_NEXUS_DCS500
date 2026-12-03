package server

import (
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"net/http"
	"strings"

	"nexus-dcs/compiler"
)

func (a *API) compileSignature(projectID string) string {
	h := sha256.New()
	pous, _ := a.store.ListPous(projectID)
	for _, p := range pous {
		fmt.Fprintf(h, "P|%s|%s|%s|%s|%s\n", p.ID, p.Name, p.Kind, p.InstanceOf, p.Body)
	}
	tags, _ := a.store.ListTags(projectID)
	for _, t := range tags {
		fmt.Fprintf(h, "T|%s|%s|%s|%s|%t\n", t.Name, t.Type, t.Address, t.Binding, t.Retain)
	}
	for _, l := range a.store.orderedLibraries(projectID) {
		fmt.Fprintf(h, "L|%s|%s|%s|%s\n", l.Name, l.Version, l.Visibility, l.Content)
	}
	return hex.EncodeToString(h.Sum(nil))
}

func (a *API) compileProject(w http.ResponseWriter, r *http.Request) {
	id := r.PathValue("id")
	sig := a.compileSignature(id)
	force := r.URL.Query().Get("force") == "1"
	a.compileMu.Lock()
	cached, ok := a.compileCache[id]
	a.compileMu.Unlock()
	if !force && ok && cached.Signature == sig {
		w.Header().Set("Content-Type", "application/json")
		w.Header().Set("X-Compile-Cache", "hit")
		_, _ = w.Write(cached.Body)
		return
	}
	var payload map[string]any
	var status int
	var code, msg string
	if force {
		payload, status, code, msg = a.compileProjectPayload(id)
	} else {
		payload, status, code, msg = a.compileProjectIncremental(id)
	}
	if payload == nil {
		writeErr(w, status, code, msg)
		return
	}
	{
		okv, _ := payload["ok"].(bool)
		n := 0
		if arr, ok := payload["results"].([]pouResultDTO); ok {
			n = len(arr)
		}
		sev := "info"
		if !okv {
			sev = "error"
		}
		a.store.LogEvent(id, "compile", sev, fmt.Sprintf("compile ok=%t pous=%d selected=%v", okv, n, payload["_selected"]))
	}
	if sel, ok := payload["_selected"].(int); ok {
		delete(payload, "_selected")
		w.Header().Set("X-Compile-Selected", fmt.Sprint(sel))
	}
	data, err := json.Marshal(payload)
	if err != nil {
		writeErr(w, 500, "E_JSON", err.Error())
		return
	}
	a.compileMu.Lock()
	a.compileCache[id] = compileCacheEntry{Signature: sig, Body: data}
	a.compileMu.Unlock()
	w.Header().Set("Content-Type", "application/json")
	w.Header().Set("X-Compile-Cache", "miss")
	_, _ = w.Write(data)
}

func (a *API) compileProjectPayload(projectID string) (map[string]any, int, string, string) {
	pous, err := a.store.ListPous(projectID)
	if err != nil {
		return nil, 500, "E_DB", err.Error()
	}
	if len(pous) == 0 {
		return nil, 400, "E_PROJECT", "no POUs"
	}
	srcs := []compiler.Source{}
	for _, lib := range a.store.orderedLibraries(projectID) {
		if strings.TrimSpace(lib.Content) == "" {
			continue
		}
		srcs = append(srcs, compiler.Source{Namespace: lib.Name, Body: lib.Content, Visible: lib.Visibility != "PRIVATE"})
	}
	for _, p := range pous {
		if p.Kind == "INSTANCE_DB" {
			continue
		}
		src, err := pouSource(p)
		if err != nil {
			return nil, 400, "E_FBD", err.Error()
		}
		srcs = append(srcs, compiler.Source{Body: src})
	}
	results, diags := compiler.CompileProjectWithModel(srcs, a.globalVars(projectID), a.instanceDecls(projectID))
	out := make([]pouResultDTO, 0, len(results))
	for _, res := range results {
		out = append(out, toDTO(res))
	}
	return map[string]any{"ok": !diags.HasErrors(), "results": out}, 200, "", ""
}

type compileCacheEntry struct {
	Signature string
	Body      []byte
}

// 保留原有 DTO/辅助函数本文件已有，见下。

type diagDTO struct {
	Severity int    `json:"severity"`
	Line     int    `json:"line"`
	Col      int    `json:"col"`
	Code     string `json:"code"`
	Message  string `json:"message"`
}

type pouResultDTO struct {
	Name        string    `json:"name"`
	Kind        string    `json:"kind"`
	Language    string    `json:"language"`
	Diagnostics []diagDTO `json:"diagnostics"`
	IRCount     int       `json:"irCount"`
	Lines       []int     `json:"lines,omitempty"`
	Package     string    `json:"package,omitempty"`
}

func toDTO(r compiler.Result) pouResultDTO {
	out := pouResultDTO{IRCount: 0, Diagnostics: []diagDTO{}}
	if r.Pou != nil {
		out.Name = r.Pou.Name
		out.Kind = string(r.Pou.Kind)
		out.Language = "ST"
	}
	for _, d := range r.Diagnostics {
		out.Diagnostics = append(out.Diagnostics, diagDTO{Severity: int(d.Severity), Line: d.Line, Col: d.Col, Code: d.Code, Message: d.Message})
	}
	if r.IR != nil {
		out.IRCount = len(r.IR.Instrs)
		out.Lines = make([]int, len(r.IR.Instrs))
		for i, ins := range r.IR.Instrs {
			out.Lines[i] = ins.Line
		}
	}
	if r.Pou != nil && r.Pou.Kind == compiler.Program && !r.Diagnostics.HasErrors() {
		if pkg, err := (compiler.NSCBackend{}).Emit(r.IR); err == nil {
			out.Package = base64.StdEncoding.EncodeToString(pkg)
		}
	}
	return out
}

func (a *API) compile(w http.ResponseWriter, r *http.Request) {
	var in struct {
		Sources []string `json:"sources"`
	}
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil || len(in.Sources) == 0 {
		writeErr(w, 400, "E_JSON", "sources required")
		return
	}
	results, diags := compiler.CompileUnit(in.Sources)
	out := make([]pouResultDTO, 0, len(results))
	for _, res := range results {
		out = append(out, toDTO(res))
	}
	writeJSON(w, 200, map[string]any{"ok": !diags.HasErrors(), "results": out})
}

func (a *API) globalVars(projectID string) []compiler.VarDecl {
	tags, err := a.store.ListTags(projectID)
	if err != nil {
		return nil
	}
	out := make([]compiler.VarDecl, 0, len(tags))
	for _, t := range tags {
		out = append(out, compiler.VarDecl{Name: t.Name, Type: t.Type, Scope: compiler.ScopeLocal, Retain: t.Retain})
	}
	return out
}

func (a *API) instanceDecls(projectID string) []compiler.InstanceDecl {
	pous, err := a.store.ListPous(projectID)
	if err != nil {
		return nil
	}
	byID := map[string]Pou{}
	for _, p := range pous {
		byID[p.ID] = p
	}
	var out []compiler.InstanceDecl
	for _, p := range pous {
		if p.Kind != "INSTANCE_DB" || p.InstanceOf == "" {
			continue
		}
		if fb, ok := byID[p.InstanceOf]; ok && fb.Kind == "FUNCTION_BLOCK" {
			out = append(out, compiler.InstanceDecl{Name: p.Name, FB: fb.Name})
		}
	}
	return out
}

func pouSource(p Pou) (string, error) {
	if p.Language == "FBD" {
		st, _, err := FbdToST([]byte(p.Body))
		if err != nil {
			return "", err
		}
		return st, nil
	}
	return p.Body, nil
}
