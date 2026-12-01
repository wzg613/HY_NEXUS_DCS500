package server

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"net"
	"net/http"
	"os"
)

func machineID() string {
	h := sha256.New()
	if host, err := os.Hostname(); err == nil {
		h.Write([]byte(host))
	}
	if ifs, err := net.Interfaces(); err == nil {
		for _, i := range ifs {
			if len(i.HardwareAddr) > 0 {
				h.Write(i.HardwareAddr)
			}
		}
	}
	return hex.EncodeToString(h.Sum(nil))[:16]
}

type License struct {
	Status    string   `json:"status"` // valid / unlicensed / mismatch
	Plan      string   `json:"plan"`   // perpetual
	MachineID string   `json:"machineId"`
	Customer  string   `json:"customer,omitempty"`
	Features  []string `json:"features,omitempty"`
}

func (a *API) licenseInfo(w http.ResponseWriter, _ *http.Request) {
	id := machineID()
	path := os.Getenv("NEXUS_LICENSE_FILE")
	if path == "" {
		path = "license.json"
	}
	data, err := os.ReadFile(path)
	if err != nil {
		writeJSON(w, 200, License{Status: "unlicensed", Plan: "perpetual", MachineID: id})
		return
	}
	var lic License
	if json.Unmarshal(data, &lic) != nil {
		writeJSON(w, 200, License{Status: "invalid", Plan: "perpetual", MachineID: id})
		return
	}
	lic.MachineID = id
	lic.Plan = "perpetual"
	if lic.Status == "" {
		lic.Status = "valid"
	}
	writeJSON(w, 200, lic)
}
