package server

import (
	"encoding/json"
	"net/http"
)

type DeviceModule struct {
	ID       string `json:"id"`
	DeviceID string `json:"deviceId"`
	Slot     int    `json:"slot"`
	Name     string `json:"name"`
	Type     string `json:"type"`
	Params   string `json:"params"`
}

func (s *Store) ListModules(deviceID string) ([]DeviceModule, error) {
	rows, err := s.db.Query(`SELECT id,device_id,slot,name,type,COALESCE(params_json,'{}') FROM device_modules WHERE device_id=? ORDER BY slot`, deviceID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []DeviceModule{}
	for rows.Next() {
		var m DeviceModule
		if err := rows.Scan(&m.ID, &m.DeviceID, &m.Slot, &m.Name, &m.Type, &m.Params); err != nil {
			return nil, err
		}
		out = append(out, m)
	}
	return out, rows.Err()
}

func (s *Store) CreateModule(m DeviceModule) (DeviceModule, error) {
	if err := ValidateModuleParams(m.Type, m.Params); err != nil {
		return m, err
	}
	if m.ID == "" {
		m.ID = NewID("mod")
	}
	if m.Params == "" {
		m.Params = "{}"
	}
	_, err := s.db.Exec(`INSERT INTO device_modules(id,device_id,slot,name,type,params_json) VALUES(?,?,?,?,?,?)`,
		m.ID, m.DeviceID, m.Slot, m.Name, m.Type, m.Params)
	return m, err
}

func (s *Store) UpdateModule(m DeviceModule) (DeviceModule, error) {
	if err := ValidateModuleParams(m.Type, m.Params); err != nil {
		return m, err
	}
	_, err := s.db.Exec(`UPDATE device_modules SET slot=?,name=?,type=?,params_json=? WHERE id=?`,
		m.Slot, m.Name, m.Type, m.Params, m.ID)
	return m, err
}

func (s *Store) DeleteModule(id string) error {
	_, err := s.db.Exec(`DELETE FROM device_modules WHERE id=?`, id)
	return err
}

func (a *API) listModules(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListModules(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"modules": list})
}

func (a *API) createModule(w http.ResponseWriter, r *http.Request) {
	var m DeviceModule
	if err := json.NewDecoder(r.Body).Decode(&m); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	m.DeviceID = r.PathValue("id")
	out, err := a.store.CreateModule(m)
	if err != nil {
		writeErr(w, 400, "E_MODULE", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) updateModule(w http.ResponseWriter, r *http.Request) {
	var m DeviceModule
	if err := json.NewDecoder(r.Body).Decode(&m); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	m.ID = r.PathValue("id")
	out, err := a.store.UpdateModule(m)
	if err != nil {
		writeErr(w, 400, "E_MODULE", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (a *API) deleteModule(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeleteModule(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}

func (a *API) moduleTemplates(w http.ResponseWriter, r *http.Request) {
	writeJSON(w, 200, map[string]any{"templates": moduleTemplates})
}

type HardwareConfig struct {
	Schema  string         `json:"schema"`
	Project Project        `json:"project"`
	Devices []Device       `json:"devices"`
	Modules []DeviceModule `json:"modules"`
	Points  []DevicePoint  `json:"points"`
}

func (a *API) hardwareConfig(w http.ResponseWriter, r *http.Request) {
	id := r.PathValue("id")
	p, err := a.store.GetProject(id)
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	devices, _ := a.store.ListDevices(id)
	modules := []DeviceModule{}
	points := []DevicePoint{}
	for _, d := range devices {
		ml, _ := a.store.ListModules(d.ID)
		modules = append(modules, ml...)
		pl, _ := a.store.ListPoints(d.ID)
		points = append(points, pl...)
	}
	writeJSON(w, 200, HardwareConfig{Schema: "nexus.dcs.hardware/1", Project: p, Devices: devices, Modules: modules, Points: points})
}
