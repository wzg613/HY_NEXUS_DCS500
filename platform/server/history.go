package server

import (
	"net/http"
	"os"
	"strconv"
	"time"
)

type HistorySample struct {
	TS      string  `json:"ts"`
	Value   float64 `json:"value"`
	Quality string  `json:"quality"`
}

func (s *Store) AddHistory(deviceID, pointID string, value float64, quality string) {
	_, _ = s.db.Exec(`INSERT INTO point_history(device_id,point_id,ts,value,quality) VALUES(?,?,?,?,?)`,
		deviceID, pointID, time.Now().Format(time.RFC3339), value, quality)
}

func (s *Store) ListHistory(deviceID, pointID string, since time.Time, limit int) ([]HistorySample, error) {
	if limit <= 0 || limit > 5000 {
		limit = 1000
	}
	rows, err := s.db.Query(`SELECT ts,value,quality FROM point_history WHERE device_id=? AND point_id=? AND ts>=? ORDER BY ts DESC LIMIT ?`,
		deviceID, pointID, since.Format(time.RFC3339), limit)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []HistorySample{}
	for rows.Next() {
		var h HistorySample
		if err := rows.Scan(&h.TS, &h.Value, &h.Quality); err != nil {
			return nil, err
		}
		out = append(out, h)
	}
	return out, rows.Err()
}

func (s *Store) TrimHistory(before time.Time) {
	_, _ = s.db.Exec(`DELETE FROM point_history WHERE ts < ?`, before.Format(time.RFC3339))
}

func (a *API) deviceHistory(w http.ResponseWriter, r *http.Request) {
	pointID := r.URL.Query().Get("pointId")
	if pointID == "" {
		writeErr(w, 400, "E_POINT", "pointId required")
		return
	}
	p, err := a.store.GetPoint(pointID)
	if err != nil || p.DeviceID != r.PathValue("id") {
		writeErr(w, 404, "E_POINT", "point not found")
		return
	}
	minutes, _ := strconv.Atoi(r.URL.Query().Get("minutes"))
	if minutes <= 0 || minutes > 1440 {
		minutes = 60
	}
	samples, err := a.store.ListHistory(p.DeviceID, p.ID, time.Now().Add(-time.Duration(minutes)*time.Minute), 1000)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"point": p.Name, "minutes": minutes, "samples": samples})
}

func historyInterval() time.Duration {
	if v := os.Getenv("NEXUS_HISTORY_SEC"); v != "" {
		if n, err := strconv.Atoi(v); err == nil && n >= 1 {
			return time.Duration(n) * time.Second
		}
	}
	return 5 * time.Second
}
