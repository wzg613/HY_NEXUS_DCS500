package server

import "net/http"

func (a *API) listAlarms(w http.ResponseWriter, r *http.Request) {
	pous, err := a.store.ListPous(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	type alarm struct {
		Variable string `json:"variable"`
		Target   string `json:"target"`
		Failures int    `json:"failures"`
		Error    string `json:"error"`
	}
	out := []alarm{}
	for _, p := range pous {
		vars, _ := a.store.ListVariables(p.ID)
		for _, v := range vars {
			n := a.acq.WriteFailures(v.ID)
			if n > 0 {
				out = append(out, alarm{Variable: v.Name, Target: v.Target, Failures: n, Error: a.acq.WriteError(v.ID)})
			}
		}
	}
	writeJSON(w, 200, map[string]any{"alarms": out})
}
