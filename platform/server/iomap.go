package server

import (
	"net/http"
	"strings"
)

type IOMapEntry struct {
	TagID      string `json:"tagId"`
	TagName    string `json:"tagName"`
	Type       string `json:"type"`
	Address    string `json:"address,omitempty"`
	Binding    string `json:"binding,omitempty"`
	DeviceID   string `json:"deviceId,omitempty"`
	DeviceName string `json:"deviceName,omitempty"`
	PointID    string `json:"pointId,omitempty"`
	PointName  string `json:"pointName,omitempty"`
	PointType  string `json:"pointType,omitempty"`
	ReadOnly   bool   `json:"readonly"`
}

func (a *API) ioMap(w http.ResponseWriter, r *http.Request) {
	projectID := r.PathValue("id")
	tags, err := a.store.ListTags(projectID)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	devices, _ := a.store.ListDevices(projectID)
	devName := map[string]string{}
	pointName := map[string]string{}
	pointType := map[string]string{}
	devOfPoint := map[string]string{}
	for _, d := range devices {
		devName[d.ID] = d.Name
		pts, _ := a.store.ListPoints(d.ID)
		for _, p := range pts {
			pointName[p.ID] = p.Name
			pointType[p.ID] = p.Type
			devOfPoint[p.ID] = d.ID
		}
	}
	out := make([]IOMapEntry, 0, len(tags))
	for _, t := range tags {
		e := IOMapEntry{TagID: t.ID, TagName: t.Name, Type: t.Type, Address: t.Address, Binding: t.Binding, ReadOnly: t.ReadOnly}
		if strings.HasPrefix(t.Binding, "dev:") {
			parts := strings.Split(t.Binding, ":")
			if len(parts) == 3 {
				e.DeviceID = parts[1]
				e.PointID = parts[2]
				e.DeviceName = devName[e.DeviceID]
				e.PointName = pointName[e.PointID]
				e.PointType = pointType[e.PointID]
			}
		}
		out = append(out, e)
	}
	writeJSON(w, 200, map[string]any{"entries": out})
}
