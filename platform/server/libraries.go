package server

import (
	"encoding/json"
	"net/http"
)

type Library struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	Name      string `json:"name"`
	Version   string `json:"version"`
	Content   string `json:"content"`
}

func (s *Store) ListLibraries(projectID string) ([]Library, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,version,COALESCE(content,'') FROM libraries WHERE project_id=? ORDER BY name`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Library{}
	for rows.Next() {
		var l Library
		if err := rows.Scan(&l.ID, &l.ProjectID, &l.Name, &l.Version, &l.Content); err != nil {
			return nil, err
		}
		out = append(out, l)
	}
	return out, rows.Err()
}

func (s *Store) CreateLibrary(l Library) (Library, error) {
	if l.ID == "" {
		l.ID = NewID("lib")
	}
	_, err := s.db.Exec(`INSERT INTO libraries(id,project_id,name,version,content) VALUES(?,?,?,?,?)`,
		l.ID, l.ProjectID, l.Name, l.Version, l.Content)
	return l, err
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
