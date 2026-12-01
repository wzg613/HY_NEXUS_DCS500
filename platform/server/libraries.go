package server

import (
	"encoding/json"
	"fmt"
	"net/http"
	"strings"
)

type Library struct {
	ID           string   `json:"id"`
	ProjectID    string   `json:"projectId"`
	Name         string   `json:"name"`
	Version      string   `json:"version"`
	Content      string   `json:"content"`
	Visibility   string   `json:"visibility,omitempty"`
	Dependencies []string `json:"dependencies,omitempty"`
}

func (s *Store) ListLibraries(projectID string) ([]Library, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,version,COALESCE(content,''),COALESCE(visibility,'PUBLIC') FROM libraries WHERE project_id=? ORDER BY name`, projectID)
	if err != nil {
		return nil, err
	}
	out := []Library{}
	for rows.Next() {
		var l Library
		if err := rows.Scan(&l.ID, &l.ProjectID, &l.Name, &l.Version, &l.Content, &l.Visibility); err != nil {
			rows.Close()
			return nil, err
		}
		out = append(out, l)
	}
	rows.Close()
	for i := range out {
		dr, err := s.db.Query(`SELECT name || '@' || version FROM library_deps WHERE library_id=? ORDER BY name`, out[i].ID)
		if err != nil {
			continue
		}
		for dr.Next() {
			var dep string
			if dr.Scan(&dep) == nil {
				out[i].Dependencies = append(out[i].Dependencies, dep)
			}
		}
		dr.Close()
	}
	return out, nil
}

func (s *Store) CreateLibrary(l Library) (Library, error) {
	if l.ID == "" {
		l.ID = NewID("lib")
	}
	_, err := s.db.Exec(`INSERT INTO libraries(id,project_id,name,version,content,visibility) VALUES(?,?,?,?,?,?)`,
		l.ID, l.ProjectID, l.Name, l.Version, l.Content, orderVisibility(l.Visibility))
	if err != nil {
		return l, err
	}
	for _, dep := range l.Dependencies {
		parts := strings.SplitN(dep, "@", 2)
		name, ver := parts[0], ""
		if len(parts) == 2 {
			ver = parts[1]
		}
		_, _ = s.db.Exec(`INSERT INTO library_deps(library_id,name,version) VALUES(?,?,?)`, l.ID, name, ver)
	}
	return l, nil
}

func (s *Store) DeleteLibrary(id string) error {
	_, err := s.db.Exec(`DELETE FROM libraries WHERE id=?`, id)
	return err
}

func (a *API) listLibraries(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListLibraries(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"libraries": list})
}

func (a *API) createLibrary(w http.ResponseWriter, r *http.Request) {
	var l Library
	if err := json.NewDecoder(r.Body).Decode(&l); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	l.ProjectID = r.PathValue("id")
	out, err := a.store.CreateLibrary(l)
	if err != nil {
		writeErr(w, 400, "E_LIB", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) deleteLibrary(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeleteLibrary(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}

func orderVisibility(v string) string {
	if v == "" {
		return "PUBLIC"
	}
	return v
}

func (s *Store) ValidateLibraries(projectID string) error {
	libs, err := s.ListLibraries(projectID)
	if err != nil {
		return err
	}
	byName := map[string]Library{}
	for _, l := range libs {
		if old, ok := byName[l.Name]; ok && old.Version != l.Version {
			return fmt.Errorf("库 %s 存在版本冲突: %s vs %s", l.Name, old.Version, l.Version)
		}
		byName[l.Name] = l
	}
	for _, l := range libs {
		for _, dep := range l.Dependencies {
			parts := strings.SplitN(dep, "@", 2)
			d, ok := byName[parts[0]]
			if !ok {
				return fmt.Errorf("库 %s 依赖 %s 不存在", l.Name, parts[0])
			}
			if len(parts) == 2 && parts[1] != "" && parts[1] != d.Version {
				return fmt.Errorf("库 %s 依赖 %s@%s, 实际版本 %s", l.Name, parts[0], parts[1], d.Version)
			}
		}
	}
	return nil
}
