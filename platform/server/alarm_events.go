package server

import (
	"net/http"
	"time"
)

type AlarmEvent struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	Variable  string `json:"variable"`
	Target    string `json:"target"`
	Message   string `json:"message"`
	Severity  string `json:"severity"`
	CreatedAt string `json:"createdAt"`
	Acked     bool   `json:"acked"`
}

func (s *Store) AddAlarm(projectID, variable, target, message, severity string) {
	_, _ = s.db.Exec(`INSERT INTO alarm_events(id,project_id,variable,target,message,severity,created_at,acked) VALUES(?,?,?,?,?,?,?,0)`,
		NewID("alm"), projectID, variable, target, message, severity, time.Now().Format(time.RFC3339))
}

func (s *Store) ListAlarms(projectID string, limit int) ([]AlarmEvent, error) {
	if limit <= 0 || limit > 500 {
		limit = 100
	}
	rows, err := s.db.Query(`SELECT id,project_id,variable,COALESCE(target,''),message,severity,created_at,acked FROM alarm_events WHERE project_id=? ORDER BY created_at DESC LIMIT ?`, projectID, limit)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []AlarmEvent{}
	for rows.Next() {
		var a AlarmEvent
		var acked int
		if err := rows.Scan(&a.ID, &a.ProjectID, &a.Variable, &a.Target, &a.Message, &a.Severity, &a.CreatedAt, &acked); err != nil {
			return nil, err
		}
		a.Acked = acked != 0
		out = append(out, a)
	}
	return out, rows.Err()
}

func (s *Store) AckAlarm(id string) error {
	_, err := s.db.Exec(`UPDATE alarm_events SET acked=1 WHERE id=?`, id)
	return err
}

func (a *API) listAlarmEvents(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListAlarms(r.PathValue("id"), 100)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"events": list})
}

func (a *API) ackAlarmEvent(w http.ResponseWriter, r *http.Request) {
	if err := a.store.AckAlarm(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}
