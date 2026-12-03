package server

import (
	"encoding/json"
	"net/http"
	"os"
)

func (s *Store) ListPoints(deviceID string) ([]DevicePoint, error) {
	rows, err := s.db.Query(`SELECT id,device_id,name,function,address,type,scale,COALESCE(unit,''),COALESCE(byte_order,'AB'),COALESCE(word_order,'AB'),COALESCE(module_id,'') FROM device_points WHERE device_id=? ORDER BY address`, deviceID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []DevicePoint{}
	for rows.Next() {
		var p DevicePoint
		if err := rows.Scan(&p.ID, &p.DeviceID, &p.Name, &p.Function, &p.Address, &p.Type, &p.Scale, &p.Unit, &p.ByteOrder, &p.WordOrder, &p.ModuleID); err != nil {
			return nil, err
		}
		out = append(out, p)
	}
	return out, rows.Err()
}

func (s *Store) CreatePoint(p DevicePoint) (DevicePoint, error) {
	if p.ID == "" {
		p.ID = NewID("pt")
	}
	if p.Scale == 0 {
		p.Scale = 1
	}
	_, err := s.db.Exec(`INSERT INTO device_points(id,device_id,name,function,address,type,scale,unit,byte_order,word_order,module_id) VALUES(?,?,?,?,?,?,?,?,?,?,?)`,
		p.ID, p.DeviceID, p.Name, p.Function, p.Address, p.Type, p.Scale, p.Unit, orderOrDefault(p.ByteOrder), orderOrDefault(p.WordOrder), p.ModuleID)
	return p, err
}

func (s *Store) UpdatePoint(p DevicePoint) (DevicePoint, error) {
	_, err := s.db.Exec(`UPDATE device_points SET name=?,function=?,address=?,type=?,scale=?,unit=?,byte_order=?,word_order=?,module_id=? WHERE id=?`,
		p.Name, p.Function, p.Address, p.Type, p.Scale, p.Unit, orderOrDefault(p.ByteOrder), orderOrDefault(p.WordOrder), p.ModuleID, p.ID)
	return p, err
}

func (s *Store) DeletePoint(id string) error {
	_, err := s.db.Exec(`DELETE FROM device_points WHERE id=?`, id)
	return err
}

func (a *API) listPoints(w http.ResponseWriter, r *http.Request) {
	list, err := a.store.ListPoints(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"points": list})
}

func (a *API) createPoint(w http.ResponseWriter, r *http.Request) {
	lic := loadLicense()
	if os.Getenv("NEXUS_ENFORCE_LICENSE") == "1" && lic.Limits.MaxPoints > 0 {
		if a.store.CountPoints(r.PathValue("id")) >= lic.Limits.MaxPoints {
			writeErr(w, 403, "E_LICENSE", "point limit exceeded")
			return
		}
	}
	var p DevicePoint
	if err := json.NewDecoder(r.Body).Decode(&p); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p.DeviceID = r.PathValue("id")
	if !a.store.moduleBelongsTo(p.ModuleID, p.DeviceID) {
		writeErr(w, 400, "E_MODULE", "module not on device")
		return
	}
	out, err := a.store.CreatePoint(p)
	if err != nil {
		writeErr(w, 400, "E_POINT", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) updatePoint(w http.ResponseWriter, r *http.Request) {
	var p DevicePoint
	if err := json.NewDecoder(r.Body).Decode(&p); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p.ID = r.PathValue("id")
	if p.DeviceID == "" {
		_ = a.store.db.QueryRow(`SELECT device_id FROM device_points WHERE id=?`, p.ID).Scan(&p.DeviceID)
	}
	if !a.store.moduleBelongsTo(p.ModuleID, p.DeviceID) {
		writeErr(w, 400, "E_MODULE", "module not on device")
		return
	}
	out, err := a.store.UpdatePoint(p)
	if err != nil {
		writeErr(w, 400, "E_POINT", err.Error())
		return
	}
	writeJSON(w, 200, out)
}

func (a *API) deletePoint(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeletePoint(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}

func orderOrDefault(v string) string {
	if v == "" {
		return "AB"
	}
	return v
}

func (s *Store) moduleBelongsTo(moduleID, deviceID string) bool {
	if moduleID == "" {
		return true
	}
	var dev string
	if err := s.db.QueryRow(`SELECT device_id FROM device_modules WHERE id=?`, moduleID).Scan(&dev); err != nil {
		return false
	}
	return dev == deviceID
}
