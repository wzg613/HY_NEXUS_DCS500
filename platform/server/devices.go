package server

import (
	"encoding/json"
	"net/http"
	"os"
)

func (s *Store) ListDevices(projectID string) ([]Device, error) {
	rows, err := s.db.Query(`SELECT id,project_id,COALESCE(name,''),type,COALESCE(protocol,''),COALESCE(address,''),COALESCE(params_json,'{}'),COALESCE(byte_order,'AB'),COALESCE(word_order,'AB') FROM devices WHERE project_id=? ORDER BY rowid`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Device{}
	for rows.Next() {
		var d Device
		if err := rows.Scan(&d.ID, &d.ProjectID, &d.Name, &d.Type, &d.Protocol, &d.Address, &d.Params, &d.ByteOrder, &d.WordOrder); err != nil {
			return nil, err
		}
		out = append(out, d)
	}
	return out, rows.Err()
}

func (s *Store) ListAllDevices() ([]Device, error) {
	rows, err := s.db.Query(`SELECT id,project_id,COALESCE(name,''),type,COALESCE(protocol,''),COALESCE(address,''),COALESCE(params_json,'{}'),COALESCE(byte_order,'AB'),COALESCE(word_order,'AB') FROM devices`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Device{}
	for rows.Next() {
		var d Device
		if err := rows.Scan(&d.ID, &d.ProjectID, &d.Name, &d.Type, &d.Protocol, &d.Address, &d.Params, &d.ByteOrder, &d.WordOrder); err != nil {
			return nil, err
		}
		out = append(out, d)
	}
	return out, rows.Err()
}

func (s *Store) CreateDevice(d Device) (Device, error) {
	if d.ID == "" {
		d.ID = NewID("dev")
	}
	if d.Params == "" {
		d.Params = "{}"
	}
	_, err := s.db.Exec(`INSERT INTO devices(id,project_id,name,type,protocol,address,params_json,byte_order,word_order) VALUES(?,?,?,?,?,?,?,?,?)`,
		d.ID, d.ProjectID, d.Name, d.Type, d.Protocol, d.Address, d.Params, orderOrDefault(d.ByteOrder), orderOrDefault(d.WordOrder))
	return d, err
}

func (s *Store) UpdateDevice(d Device) (Device, error) {
	_, err := s.db.Exec(`UPDATE devices SET name=?,type=?,protocol=?,address=?,params_json=?,byte_order=?,word_order=? WHERE id=?`,
		d.Name, d.Type, d.Protocol, d.Address, d.Params, orderOrDefault(d.ByteOrder), orderOrDefault(d.WordOrder), d.ID)
	return d, err
}

func (s *Store) DeleteDevice(id string) error {
	_, err := s.db.Exec(`DELETE FROM devices WHERE id=?`, id)
	return err
}

func (a *API) listDevices(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListDevices(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"devices": list})
}

func (a *API) createDevice(w http.ResponseWriter, r *http.Request) {
	lic := loadLicense()
	if os.Getenv("NEXUS_ENFORCE_LICENSE") == "1" && lic.Limits.MaxDevices > 0 {
		if a.store.CountDevices(r.PathValue("id")) >= lic.Limits.MaxDevices {
			writeErr(w, 403, "E_LICENSE", "device limit exceeded")
			return
		}
	}
	var d Device
	if err := json.NewDecoder(r.Body).Decode(&d); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	d.ProjectID = r.PathValue("id")
	out, err := a.store.CreateDevice(d)
	if err != nil {
		writeErr(w, 400, "E_DEVICE", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) updateDevice(w http.ResponseWriter, r *http.Request) {
	var d Device
	if err := json.NewDecoder(r.Body).Decode(&d); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	d.ID = r.PathValue("id")
	out, err := a.store.UpdateDevice(d)
	if err != nil {
		writeErr(w, 400, "E_DEVICE", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (a *API) deleteDevice(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeleteDevice(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}
