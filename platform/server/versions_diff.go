package server

import (
	"encoding/json"
	"net/http"
)

func (a *API) diffVersion(w http.ResponseWriter, r *http.Request) {
	_, data, err := a.store.GetVersion(r.PathValue("vid"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "version not found")
		return
	}
	var exp ProjectExport
	if err := json.Unmarshal(data, &exp); err != nil {
		writeErr(w, 400, "E_VERSION", "corrupt")
		return
	}
	cur, err := a.buildExport(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	old := map[string]string{}
	for _, p := range exp.Pous {
		old[p.Name] = p.Body
	}
	now := map[string]string{}
	for _, p := range cur.Pous {
		now[p.Name] = p.Body
	}
	added, removed, changed := []string{}, []string{}, []string{}
	for n, b := range now {
		if ob, ok := old[n]; !ok {
			added = append(added, n)
		} else if ob != b {
			changed = append(changed, n)
		}
	}
	for n := range old {
		if _, ok := now[n]; !ok {
			removed = append(removed, n)
		}
	}
	writeJSON(w, 200, map[string]any{"added": added, "removed": removed, "changed": changed})
}
