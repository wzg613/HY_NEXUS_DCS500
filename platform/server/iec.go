package server

import (
	"encoding/json"
	"net/http"
	"strings"
)

func (s *Store) ListTasks(projectID string) ([]Task, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,kind,interval_ms,priority,COALESCE(program_id,''),enabled FROM tasks WHERE project_id=? ORDER BY priority,name`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Task{}
	for rows.Next() {
		var t Task
		var en int
		if err := rows.Scan(&t.ID, &t.ProjectID, &t.Name, &t.Kind, &t.IntervalMs, &t.Priority, &t.ProgramID, &en); err != nil {
			return nil, err
		}
		t.Enabled = en != 0
		out = append(out, t)
	}
	return out, rows.Err()
}

func (s *Store) CreateTask(t Task) (Task, error) {
	if t.ID == "" {
		t.ID = NewID("task")
	}
	if t.Kind == "" {
		t.Kind = "cyclic"
	}
	if t.IntervalMs <= 0 {
		t.IntervalMs = 100
	}
	if t.Priority <= 0 {
		t.Priority = 1
	}
	_, err := s.db.Exec(`INSERT INTO tasks(id,project_id,name,kind,interval_ms,priority,program_id,enabled) VALUES(?,?,?,?,?,?,?,?)`,
		t.ID, t.ProjectID, t.Name, t.Kind, t.IntervalMs, t.Priority, t.ProgramID, boolInt(t.Enabled))
	return t, err
}

func (s *Store) UpdateTask(t Task) (Task, error) {
	_, err := s.db.Exec(`UPDATE tasks SET name=?,kind=?,interval_ms=?,priority=?,program_id=?,enabled=? WHERE id=?`,
		t.Name, t.Kind, t.IntervalMs, t.Priority, t.ProgramID, boolInt(t.Enabled), t.ID)
	return t, err
}

func (s *Store) DeleteTask(id string) error {
	_, err := s.db.Exec(`DELETE FROM tasks WHERE id=?`, id)
	return err
}

func (s *Store) ListTags(projectID string) ([]GlobalTag, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,type,COALESCE(address,''),COALESCE(binding,''),COALESCE(comment,''),readonly,retain FROM global_tags WHERE project_id=? ORDER BY name`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []GlobalTag{}
	for rows.Next() {
		var t GlobalTag
		var ro, re int
		if err := rows.Scan(&t.ID, &t.ProjectID, &t.Name, &t.Type, &t.Address, &t.Binding, &t.Comment, &ro, &re); err != nil {
			return nil, err
		}
		t.ReadOnly, t.Retain = ro != 0, re != 0
		out = append(out, t)
	}
	return out, rows.Err()
}

func (s *Store) CreateTag(t GlobalTag) (GlobalTag, error) {
	if t.ID == "" {
		t.ID = NewID("tag")
	}
	_, err := s.db.Exec(`INSERT INTO global_tags(id,project_id,name,type,address,binding,comment,readonly,retain) VALUES(?,?,?,?,?,?,?,?,?)`,
		t.ID, t.ProjectID, t.Name, t.Type, t.Address, t.Binding, t.Comment, boolInt(t.ReadOnly), boolInt(t.Retain))
	return t, err
}

func (s *Store) UpdateTag(t GlobalTag) (GlobalTag, error) {
	_, err := s.db.Exec(`UPDATE global_tags SET name=?,type=?,address=?,binding=?,comment=?,readonly=?,retain=? WHERE id=?`,
		t.Name, t.Type, t.Address, t.Binding, t.Comment, boolInt(t.ReadOnly), boolInt(t.Retain), t.ID)
	return t, err
}

func (s *Store) DeleteTag(id string) error {
	_, err := s.db.Exec(`DELETE FROM global_tags WHERE id=?`, id)
	return err
}

func (a *API) listTasks(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListTasks(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"tasks": list})
}

func (a *API) createTask(w http.ResponseWriter, r *http.Request) {
	var t Task
	if err := json.NewDecoder(r.Body).Decode(&t); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	t.ProjectID = r.PathValue("id")
	if strings.TrimSpace(t.Name) == "" {
		writeErr(w, 400, "E_TASK", "name required")
		return
	}
	if t.ProgramID != "" {
		p, err := a.store.GetPou(t.ProgramID)
		if err != nil || p.ProjectID != t.ProjectID {
			writeErr(w, 400, "E_TASK", "program not in project")
			return
		}
	}
	out, err := a.store.CreateTask(t)
	if err != nil {
		writeErr(w, 400, "E_TASK", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) updateTask(w http.ResponseWriter, r *http.Request) {
	var t Task
	if err := json.NewDecoder(r.Body).Decode(&t); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	t.ID = r.PathValue("id")
	if t.ProjectID == "" {
		if old, err := a.store.GetTask(t.ID); err == nil {
			t.ProjectID = old.ProjectID
		}
	}
	if err := a.validateTask(t.ProjectID, t); err != nil {
		writeErr(w, 400, "E_TASK", err.Error())
		return
	}
	out, err := a.store.UpdateTask(t)
	if err != nil {
		writeErr(w, 400, "E_TASK", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (a *API) deleteTask(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeleteTask(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}

func (a *API) listTags(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListTags(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"tags": list})
}

func (a *API) createTag(w http.ResponseWriter, r *http.Request) {
	var t GlobalTag
	if err := json.NewDecoder(r.Body).Decode(&t); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	t.ProjectID = r.PathValue("id")
	if strings.TrimSpace(t.Name) == "" || strings.TrimSpace(t.Type) == "" {
		writeErr(w, 400, "E_TAG", "name/type required")
		return
	}
	out, err := a.store.CreateTag(t)
	if err != nil {
		writeErr(w, 400, "E_TAG", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) updateTag(w http.ResponseWriter, r *http.Request) {
	var t GlobalTag
	if err := json.NewDecoder(r.Body).Decode(&t); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	t.ID = r.PathValue("id")
	if err := a.validateTag(t.ProjectID, t); err != nil {
		writeErr(w, 400, "E_TAG", err.Error())
		return
	}
	out, err := a.store.UpdateTag(t)
	if err != nil {
		writeErr(w, 400, "E_TAG", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (a *API) deleteTag(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeleteTag(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}

func tagTypeCompatible(tagType, pointType string) bool {
	t := strings.ToUpper(strings.TrimSpace(tagType))
	p := strings.ToUpper(strings.TrimSpace(pointType))
	if t == "BOOL" || p == "BOOL" {
		return t == p
	}
	return true
}

func (a *API) validateTag(projectID string, t GlobalTag) error {
	if strings.TrimSpace(t.Name) == "" || strings.TrimSpace(t.Type) == "" {
		return errTag("name/type required")
	}
	if strings.HasPrefix(t.Binding, "dev:") {
		parts := strings.Split(t.Binding, ":")
		if len(parts) != 3 {
			return errTag("bad device binding")
		}
		d, err := a.deviceByID(parts[1])
		if err != nil || d.ProjectID != projectID {
			return errTag("device not in project")
		}
		p, err := a.store.GetPoint(parts[2])
		if err != nil || p.DeviceID != d.ID {
			return errTag("point not in device")
		}
		if !tagTypeCompatible(t.Type, p.Type) {
			return errTag("tag/point type mismatch")
		}
		var n int
		_ = a.store.db.QueryRow(`SELECT COUNT(*) FROM global_tags WHERE project_id=? AND binding=? AND id<>?`, projectID, t.Binding, t.ID).Scan(&n)
		if n > 0 {
			return errTag("point already mapped")
		}
	}
	return nil
}

type tagError string

func (e tagError) Error() string { return string(e) }
func errTag(s string) error      { return tagError(s) }

func (a *API) validateTask(projectID string, t Task) error {
	if strings.TrimSpace(t.Name) == "" {
		return errTag("name required")
	}
	if t.Kind != "cyclic" && t.Kind != "event" {
		return errTag("kind must be cyclic/event")
	}
	if t.IntervalMs < 1 || t.IntervalMs > 60000 {
		return errTag("intervalMs out of range")
	}
	if t.Priority < 1 {
		return errTag("priority must be >=1")
	}
	if t.ProgramID != "" {
		p, err := a.store.GetPou(t.ProgramID)
		if err != nil || p.ProjectID != projectID || p.Kind != "PROGRAM" {
			return errTag("program must be PROGRAM in project")
		}
	}
	return nil
}

func (s *Store) GetTask(id string) (Task, error) {
	var t Task
	var en int
	err := s.db.QueryRow(`SELECT id,project_id,name,kind,interval_ms,priority,COALESCE(program_id,''),enabled FROM tasks WHERE id=?`, id).
		Scan(&t.ID, &t.ProjectID, &t.Name, &t.Kind, &t.IntervalMs, &t.Priority, &t.ProgramID, &en)
	t.Enabled = en != 0
	return t, err
}

func (s *Store) GetVariable(id string) (Variable, error) {
	var v Variable
	var ret, cst int
	err := s.db.QueryRow(`SELECT id,project_id,COALESCE(pou_id,''),name,type,scope,COALESCE(init,''),retain,COALESCE(comment,''),COALESCE(binding,''),COALESCE(target,''),constant FROM variables WHERE id=?`, id).
		Scan(&v.ID, &v.ProjectID, &v.PouID, &v.Name, &v.Type, &v.Scope, &v.Init, &ret, &v.Comment, &v.Binding, &v.Target, &cst)
	v.Retain = ret != 0
	v.Constant = cst != 0
	return v, err
}
