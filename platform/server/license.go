package server

import (
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"net"
	"net/http"
	"os"
	"time"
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

func (s *Store) CountProjects() int {
	var n int
	_ = s.db.QueryRow(`SELECT COUNT(*) FROM projects`).Scan(&n)
	return n
}

func (s *Store) CountDevices(projectID string) int {
	var n int
	_ = s.db.QueryRow(`SELECT COUNT(*) FROM devices WHERE project_id=?`, projectID).Scan(&n)
	return n
}

func (s *Store) CountPoints(deviceID string) int {
	var n int
	_ = s.db.QueryRow(`SELECT COUNT(*) FROM device_points WHERE device_id=?`, deviceID).Scan(&n)
	return n
}

func loadLicense() License {
	id := machineID()
	path := os.Getenv("NEXUS_LICENSE_FILE")
	if path == "" {
		path = "license.json"
	}
	lic := License{Status: "unlicensed", Plan: "perpetual", MachineID: id}
	data, err := os.ReadFile(path)
	if err != nil {
		return lic
	}
	_ = json.Unmarshal(data, &lic)
	lic.MachineID = id
	lic.Plan = "perpetual"
	pubHex := os.Getenv("NEXUS_LICENSE_PUB")
	if pubHex == "" {
		return lic
	}
	pub, err := hex.DecodeString(pubHex)
	if err != nil || len(pub) != ed25519.PublicKeySize {
		lic.Status = "invalid"
		return lic
	}
	sig, err := hex.DecodeString(lic.Signature)
	if err != nil || len(sig) != ed25519.SignatureSize {
		return lic
	}
	payload, _ := json.Marshal(licensePayload{Customer: lic.Customer, Features: lic.Features, Limits: lic.Limits})
	if ed25519.Verify(ed25519.PublicKey(pub), payload, sig) {
		lic.Status = "valid"
	} else {
		lic.Status = "invalid"
	}
	return lic
}

func (a *API) licenseLimits() (LicenseLimits, bool) {
	lic := loadLicense()
	if lic.Status == "valid" {
		return lic.Limits, true
	}
	if os.Getenv("NEXUS_ENFORCE_LICENSE") == "1" {
		return LicenseLimits{MaxProjects: 3, MaxDevices: 5, MaxPoints: 500}, true
	}
	return LicenseLimits{}, false
}

func (a *API) checkLicense(kind string) error {
	limits, enforce := a.licenseLimits()
	if !enforce {
		return nil
	}
	if kind == "project" && limits.MaxProjects > 0 && a.store.CountProjects() >= limits.MaxProjects {
		return errLimit
	}
	return nil
}

var errLimit = errors.New("license limit exceeded")

func (a *API) activateLicense(w http.ResponseWriter, r *http.Request) {
	var in License
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	pubHex := os.Getenv("NEXUS_LICENSE_PUB")
	if pubHex == "" {
		writeErr(w, 400, "E_LICENSE", "public key not configured")
		return
	}
	pub, err := hex.DecodeString(pubHex)
	if err != nil || len(pub) != ed25519.PublicKeySize {
		writeErr(w, 400, "E_LICENSE", "bad public key")
		return
	}
	sig, err := hex.DecodeString(in.Signature)
	if err != nil {
		writeErr(w, 400, "E_LICENSE", "bad signature")
		return
	}
	payload, _ := json.Marshal(licensePayload{Customer: in.Customer, Features: in.Features, Limits: in.Limits})
	if !ed25519.Verify(ed25519.PublicKey(pub), payload, sig) {
		writeErr(w, 400, "E_LICENSE", "signature invalid")
		return
	}
	path := os.Getenv("NEXUS_LICENSE_FILE")
	if path == "" {
		path = "license.json"
	}
	data, _ := json.MarshalIndent(in, "", "  ")
	if err := os.WriteFile(path, data, 0o644); err != nil {
		writeErr(w, 500, "E_LICENSE", err.Error())
		return
	}
	writeJSON(w, 200, loadLicense())
}

func (a *API) licenseRequest(w http.ResponseWriter, _ *http.Request) {
	writeJSON(w, 200, map[string]any{"machineId": machineID(), "plan": "perpetual", "type": "activation-request"})
}

func (a *API) transferLicense(w http.ResponseWriter, _ *http.Request) {
	lic := loadLicense()
	if lic.Status != "valid" {
		writeErr(w, 400, "E_LICENSE", "no valid license")
		return
	}
	path := os.Getenv("NEXUS_LICENSE_FILE")
	if path == "" {
		path = "license.json"
	}
	if err := os.Rename(path, path+".transferred"); err != nil {
		writeErr(w, 500, "E_LICENSE", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{
		"type": "transfer-request", "machineId": lic.MachineID, "customer": lic.Customer,
		"previousMachineId": lic.MachineID, "requestedAt": time.Now().Format(time.RFC3339),
	})
}
