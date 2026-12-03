package server

import (
	"encoding/base64"
	"encoding/json"
	"net/http"
	"strings"

	"nexus-dcs/compiler"
)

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

func (a *API) compileProject(w http.ResponseWriter, r *http.Request) {
	pous, err := a.store.ListPous(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	if len(pous) == 0 {
		writeErr(w, 400, "E_PROJECT", "no POUs")
		return
	}
	srcs := []compiler.Source{}
	for _, lib := range a.store.orderedLibraries(r.PathValue("id")) {
		if strings.TrimSpace(lib.Content) == "" {
			continue
		}
		srcs = append(srcs, compiler.Source{Namespace: lib.Name, Body: lib.Content, Visible: lib.Visibility != "PRIVATE"})
	}
	for _, p := range pous {
		srcs = append(srcs, compiler.Source{Body: p.Body})
	}
	results, diags := compiler.CompileProjectWithModel(srcs, a.globalVars(r.PathValue("id")), a.instanceDecls(r.PathValue("id")))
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
