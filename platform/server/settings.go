package server

import (
	"encoding/json"
	"net/http"
	"strconv"
)

type Settings struct {
	VersionKeep  int  `json:"versionKeep"`
	AutoSnapshot bool `json:"autoSnapshot"`
	CleanupDays  int  `json:"cleanupDays"`
}

func (s *Store) GetSettings() Settings {
	out := Settings{VersionKeep: 20, AutoSnapshot: true, CleanupDays: 0}
	if v, err := s.getSetting("version.keep"); err == nil {
		if n, e := strconv.Atoi(v); e == nil {
			out.VersionKeep = n
		}
	}
	if v, err := s.getSetting("version.autoSnapshot"); err == nil {
		out.AutoSnapshot = v != "false"
	}
	if v, err := s.getSetting("version.cleanupDays"); err == nil {
		if n, e := strconv.Atoi(v); e == nil {
			out.CleanupDays = n
		}
	}
	return out
}

func (s *Store) getSetting(k string) (string, error) {
	var v string
	err := s.db.QueryRow(`SELECT value FROM settings WHERE key=?`, k).Scan(&v)
	return v, err
}

func (s *Store) SetSettings(in Settings) error {
	if in.VersionKeep < 1 {
		in.VersionKeep = 1
	}
	if in.VersionKeep > 500 {
		in.VersionKeep = 500
	}
	if in.CleanupDays < 0 {
		in.CleanupDays = 0
	}
	pairs := map[string]string{
		"version.keep":         strconv.Itoa(in.VersionKeep),
		"version.autoSnapshot": strconv.FormatBool(in.AutoSnapshot),
		"version.cleanupDays":  strconv.Itoa(in.CleanupDays),
	}
	for k, v := range pairs {
		if _, err := s.db.Exec(`INSERT INTO settings(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value`, k, v); err != nil {
			return err
		}
	}
	return nil
}

func (a *API) getSettings(w http.ResponseWriter, _ *http.Request) {
	writeJSON(w, 200, a.store.GetSettings())
}

func (a *API) putSettings(w http.ResponseWriter, r *http.Request) {
	var in Settings
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	if err := a.store.SetSettings(in); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, a.store.GetSettings())
}
