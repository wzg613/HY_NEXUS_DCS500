package server

import (
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"net"
	"net/http"
	"os"
)

type LicenseLimits struct {
	MaxProjects int `json:"maxProjects,omitempty"`
	MaxDevices  int `json:"maxDevices,omitempty"`
	MaxPoints   int `json:"maxPoints,omitempty"`
}

type License struct {
	Status    string        `json:"status"`
	Plan      string        `json:"plan"`
	MachineID string        `json:"machineId"`
	Customer  string        `json:"customer,omitempty"`
	Features  []string      `json:"features,omitempty"`
	Limits    LicenseLimits `json:"limits,omitempty"`
	Signature string        `json:"signature,omitempty"`
}

type licensePayload struct {
	Customer string        `json:"customer"`
	Features []string      `json:"features"`
	Limits   LicenseLimits `json:"limits"`
}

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
	pubHex := os.Getenv("NEXUS_LICENSE_PUB")
	if pubHex == "" {
		lic.Status = "unlicensed"
		writeJSON(w, 200, lic)
		return
	}
	pub, err := hex.DecodeString(pubHex)
	if err != nil || len(pub) != ed25519.PublicKeySize {
		lic.Status = "invalid"
		writeJSON(w, 200, lic)
		return
	}
	sig, err := hex.DecodeString(lic.Signature)
	if err != nil || len(sig) != ed25519.SignatureSize {
		lic.Status = "unlicensed"
		writeJSON(w, 200, lic)
		return
	}
	payload, _ := json.Marshal(licensePayload{Customer: lic.Customer, Features: lic.Features, Limits: lic.Limits})
	if ed25519.Verify(ed25519.PublicKey(pub), payload, sig) {
		lic.Status = "valid"
	} else {
		lic.Status = "invalid"
	}
	writeJSON(w, 200, lic)
}
