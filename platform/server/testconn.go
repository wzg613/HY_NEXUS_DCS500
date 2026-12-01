package server

import (
	"net"
	"net/http"
	"strings"
	"time"
)

func (a *API) testDevice(w http.ResponseWriter, r *http.Request) {
	d, err := a.deviceByID(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "device not found")
		return
	}
	host, port, ok := strings.Cut(d.Address, ":")
	if !ok {
		writeErr(w, 400, "E_DEVICE", "address must be host:port")
		return
	}
	start := time.Now()
	conn, err := net.DialTimeout("tcp", host+":"+port, 2*time.Second)
	if err != nil {
		writeJSON(w, 200, map[string]any{"ok": false, "error": err.Error(), "ms": time.Since(start).Milliseconds()})
		return
	}
	defer conn.Close()
	_ = conn.SetDeadline(time.Now().Add(2 * time.Second))
	regs, err := mbReadRegs(conn, 3, 1)
	if err != nil {
		writeJSON(w, 200, map[string]any{"ok": false, "error": err.Error(), "ms": time.Since(start).Milliseconds()})
		return
	}
	writeJSON(w, 200, map[string]any{"ok": true, "value": regs[0], "ms": time.Since(start).Milliseconds()})
}

func (a *API) deviceByID(id string) (Device, error) {
	list, err := a.store.ListDevices("")
	if err == nil {
		_ = list
	}
	var d Device
	err = a.store.db.QueryRow(`SELECT id,project_id,COALESCE(name,''),type,COALESCE(protocol,''),COALESCE(address,''),COALESCE(params_json,'{}'),COALESCE(byte_order,'AB'),COALESCE(word_order,'AB') FROM devices WHERE id=?`, id).
		Scan(&d.ID, &d.ProjectID, &d.Name, &d.Type, &d.Protocol, &d.Address, &d.Params, &d.ByteOrder, &d.WordOrder)
	return d, err
}
