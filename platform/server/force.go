package server

import (
	"encoding/json"
	"net/http"
)

func (a *API) forcePoint(w http.ResponseWriter, r *http.Request) {
	var in struct {
		PointID string  `json:"pointId"`
		Value   float64 `json:"value"`
	}
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p, err := a.store.GetPoint(in.PointID)
	if err != nil || p.DeviceID != r.PathValue("id") {
		writeErr(w, 404, "E_POINT", "point not found")
		return
	}
	a.acq.SetForce(p.DeviceID, p.ID, in.Value)
	writeJSON(w, 200, map[string]any{"ok": true, "forced": true})
}

func (a *API) unforcePoint(w http.ResponseWriter, r *http.Request) {
	var in struct {
		PointID string `json:"pointId"`
	}
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p, err := a.store.GetPoint(in.PointID)
	if err != nil {
		writeErr(w, 404, "E_POINT", "point not found")
		return
	}
	a.acq.ClearForce(p.DeviceID, p.ID)
	writeJSON(w, 200, map[string]any{"ok": true, "forced": false})
}
