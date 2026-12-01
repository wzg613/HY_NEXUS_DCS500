package server

import (
	"encoding/json"
	"errors"
	"net/http"
)

var errBadProject = errors.New("project name required")

type ProjectExport struct {
	Schema    string     `json:"schema"`
	Project   Project    `json:"project"`
	Pous      []Pou      `json:"pous"`
	Variables []Variable `json:"variables"`
}

func (a *API) exportProject(w http.ResponseWriter, r *http.Request) {
	p, err := a.store.GetProject(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	pous, err := a.store.ListPous(p.ID)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	vars := []Variable{}
	for _, pou := range pous {
		list, err := a.store.ListVariables(pou.ID)
		if err == nil {
			vars = append(vars, list...)
		}
	}
	writeJSON(w, 200, ProjectExport{Schema: "nexus.dcs.platform/1", Project: p, Pous: pous, Variables: vars})
}

func (a *API) importProject(w http.ResponseWriter, r *http.Request) {
	var in ProjectExport
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p, err := a.importProjectData(in)
	if err != nil {
		writeErr(w, 400, "E_IMPORT", err.Error())
		return
	}
	writeJSON(w, 201, p)
}

func (a *API) importProjectData(in ProjectExport) (Project, error) {
	if in.Project.Name == "" {
		return Project{}, errBadProject
	}
	p, err := a.store.CreateProject(Project{Name: in.Project.Name})
	if err != nil {
		return Project{}, err
	}
	idMap := map[string]string{}
	first := ""
	for _, pou := range in.Pous {
		created, err := a.store.CreatePou(Pou{ProjectID: p.ID, Name: pou.Name, Kind: pou.Kind, Language: pou.Language, Body: pou.Body})
		if err != nil {
			return Project{}, err
		}
		idMap[pou.ID] = created.ID
		if first == "" {
			first = created.ID
		}
	}
	grouped := map[string][]Variable{}
	for _, v := range in.Variables {
		nid := idMap[v.PouID]
		if nid == "" {
			nid = first
		}
		v.ID = ""
		v.ProjectID = p.ID
		v.PouID = nid
		grouped[nid] = append(grouped[nid], v)
	}
	for pouID, vs := range grouped {
		if _, _, err := a.store.UpdateVariables(pouID, vs); err != nil {
			return Project{}, err
		}
	}
	return p, nil
}
