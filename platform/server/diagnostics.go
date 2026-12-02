package server

import (
	"net/http"
	"os"
	"time"
)

type Diagnostics struct {
	Version    string `json:"version"`
	UptimeSec  int64  `json:"uptimeSec"`
	Devices    int    `json:"devices"`
	Points     int    `json:"points"`
	Values     int    `json:"values"`
	ScanMs     int64  `json:"scanMs"`
	LastScan   string `json:"lastScan"`
	Controller string `json:"controller"`
	Modbus     string `json:"modbus"`
	License    string `json:"license"`
}

func (a *API) diagnostics(w http.ResponseWriter, _ *http.Request) {
	st := a.acq.Stats()
	last := ""
	if !st.LastScan.IsZero() {
		last = st.LastScan.Format(time.RFC3339)
	}
	writeJSON(w, 200, Diagnostics{
		Version: "0.2.1", UptimeSec: int64(time.Since(a.started).Seconds()),
		Devices: st.Devices, Points: st.Points, Values: st.Values, ScanMs: st.ScanMs, LastScan: last,
		Controller: os.Getenv("NEXUS_CTRL_URL"), Modbus: os.Getenv("NEXUS_CTRL_MODBUS"),
		License: loadLicense().Status,
	})
}
