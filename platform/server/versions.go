package server

import (
	"encoding/json"
	"net/http"
	"time"
)

type ProjectVersion struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	Name      string `json:"name"`
	CreatedAt string `json:"createdAt"`
}

func (s *Store) SaveVersion(projectID, name string, data []byte) (ProjectVersion, error) {
	v := ProjectVersion{ID: NewID("ver"), ProjectID: projectID, Name: name, CreatedAt: time.Now().Format(time.RFC3339)}
	_, err := s.db.Exec(`INSERT INTO project_versions(id,project_id,name,created_at,data_json) VALUES(?,?,?,?,?)`,
		v.ID, v.ProjectID, v.Name, v.CreatedAt, string(data))
	return v, err
}

func (s *Store) ListVersions(projectID string) ([]ProjectVersion, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,created_at FROM project_versions WHERE project_id=? ORDER BY created_at DESC`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []ProjectVersion{}
	for rows.Next() {
		var v ProjectVersion
		if err := rows.Scan(&v.ID, &v.ProjectID, &v.Name, &v.CreatedAt); err != nil {
			return nil, err
		}
		out = append(out, v)
	}
	return out, rows.Err()
}

func (s *Store) GetVersion(id string) (ProjectVersion, []byte, error) {
	var v ProjectVersion
	var data string
	err := s.db.QueryRow(`SELECT id,project_id,name,created_at,data_json FROM project_versions WHERE id=?`, id).
		Scan(&v.ID, &v.ProjectID, &v.Name, &v.CreatedAt, &data)
	return v, []byte(data), err
}

func (a *API) buildExport(projectID string) (ProjectExport, error) {
	p, err := a.store.GetProject(projectID)
	if err != nil {
		return ProjectExport{}, err
	}
	pous, err := a.store.ListPous(projectID)
	if err != nil {
		return ProjectExport{}, err
	}
	vars := []Variable{}
	for _, pou := range pous {
		list, err := a.store.ListVariables(pou.ID)
		if err == nil {
			vars = append(vars, list...)
		}
	}
	devices, _ := a.store.ListDevices(projectID)
	points := []DevicePoint{}
	modules := []DeviceModule{}
	for _, d := range devices {
		list, _ := a.store.ListPoints(d.ID)
		points = append(points, list...)
		ml, _ := a.store.ListModules(d.ID)
		modules = append(modules, ml...)
	}
	forces := []ForceRecord{}
	for _, f := range a.store.projectForces(projectID) {
		forces = append(forces, f)
	}
	tasks, _ := a.store.ListTasks(projectID)
	tags, _ := a.store.ListTags(projectID)
	return ProjectExport{Schema: "nexus.dcs.platform/1", Project: p, Pous: pous, Variables: vars, Devices: devices, Points: points, Forces: forces, Tasks: tasks, Tags: tags, Modules: modules}, nil
}

func (a *API) saveVersion(w http.ResponseWriter, r *http.Request) {
	var in struct {
		Name string `json:"name"`
	}
	_ = json.NewDecoder(r.Body).Decode(&in)
	exp, err := a.buildExport(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	data, _ := json.Marshal(exp)
	v, err := a.store.SaveVersion(r.PathValue("id"), in.Name, data)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 201, v)
}

func (a *API) listVersions(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListVersions(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"versions": list})
}

func (a *API) restoreVersion(w http.ResponseWriter, r *http.Request) {
	_, data, err := a.store.GetVersion(r.PathValue("vid"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "version not found")
		return
	}
	var exp ProjectExport
	if err := json.Unmarshal(data, &exp); err != nil {
		writeErr(w, 400, "E_VERSION", "corrupt version")
		return
	}
	p, err := a.store.GetProject(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	out, err := a.importInto(p, exp, true)
	if err != nil {
		writeErr(w, 400, "E_IMPORT", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (s *Store) TrimVersions(projectID string, keep int, cleanupDays int) {
	rows, err := s.db.Query(`SELECT id FROM project_versions WHERE project_id=? ORDER BY created_at DESC`, projectID)
	if err != nil {
		return
	}
	var ids []string
	for rows.Next() {
		var id string
		if rows.Scan(&id) == nil {
			ids = append(ids, id)
		}
	}
	rows.Close()
	for i := keep; i < len(ids); i++ {
		_, _ = s.db.Exec(`DELETE FROM project_versions WHERE id=?`, ids[i])
	}
	if cleanupDays > 0 {
		cutoff := time.Now().AddDate(0, 0, -cleanupDays).Format(time.RFC3339)
		_, _ = s.db.Exec(`DELETE FROM project_versions WHERE project_id=? AND created_at < ?`, projectID, cutoff)
	}
}

func (s *Store) LoadForces() map[string]map[string]float64 {
	m, err := s.ListForces()
	if err != nil {
		return map[string]map[string]float64{}
	}
	return m
}
