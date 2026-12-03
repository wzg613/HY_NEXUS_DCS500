package server

import (
	"net/http"
	"strconv"
	"time"
)

type Event struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	TS        string `json:"ts"`
	Kind      string `json:"kind"`
	Severity  string `json:"severity"`
	Message   string `json:"message"`
}

func (s *Store) LogEvent(projectID, kind, severity, message string) {
	if projectID == "" {
		return
	}
	_, _ = s.db.Exec(`INSERT INTO event_log(id,project_id,ts,kind,severity,message) VALUES(?,?,?,?,?,?)`,
		NewID("evt"), projectID, time.Now().Format(time.RFC3339), kind, severity, message)
}

func (s *Store) ListEvents(projectID string, limit int) ([]Event, error) {
	if limit <= 0 || limit > 500 {
		limit = 100
	}
	rows, err := s.db.Query(`SELECT id,project_id,ts,kind,severity,message FROM event_log WHERE project_id=? ORDER BY ts DESC LIMIT ?`, projectID, limit)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Event{}
	for rows.Next() {
		var e Event
		if err := rows.Scan(&e.ID, &e.ProjectID, &e.TS, &e.Kind, &e.Severity, &e.Message); err != nil {
			return nil, err
		}
		out = append(out, e)
	}
	return out, rows.Err()
}

func (a *API) listEvents(w http.ResponseWriter, r *http.Request) {
	limit, _ := strconv.Atoi(r.URL.Query().Get("limit"))
	list, err := a.store.ListEvents(r.PathValue("id"), limit)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"events": list})
}
