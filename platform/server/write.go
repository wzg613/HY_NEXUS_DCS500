package server

import (
	"encoding/binary"
	"encoding/json"
	"errors"
	"math"
	"net"
	"net/http"
	"time"
)

func (s *Store) GetPoint(id string) (DevicePoint, error) {
	var p DevicePoint
	err := s.db.QueryRow(`SELECT id,device_id,name,function,address,type,scale,COALESCE(unit,''),COALESCE(byte_order,'AB'),COALESCE(word_order,'AB') FROM device_points WHERE id=?`, id).
		Scan(&p.ID, &p.DeviceID, &p.Name, &p.Function, &p.Address, &p.Type, &p.Scale, &p.Unit, &p.ByteOrder, &p.WordOrder)
	return p, err
}

func mbWriteCoil(conn net.Conn, addr uint16, on bool) error {
	v := uint16(0)
	if on {
		v = 0xFF00
	}
	body, err := mbTransact(conn, []byte{5, byte(addr >> 8), byte(addr), byte(v >> 8), byte(v)})
	if err != nil {
		return err
	}
	if len(body) < 5 {
		return errors.New("modbus: short write")
	}
	return nil
}

func mbWriteRegs(conn net.Conn, addr uint16, regs []uint16) error {
	if len(regs) == 1 {
		_, err := mbTransact(conn, []byte{6, byte(addr >> 8), byte(addr), byte(regs[0] >> 8), byte(regs[0])})
		return err
	}
	pdu := []byte{16, byte(addr >> 8), byte(addr), 0, byte(len(regs)), byte(len(regs) * 2)}
	for _, r := range regs {
		var b [2]byte
		binary.BigEndian.PutUint16(b[:], r)
		pdu = append(pdu, b[0], b[1])
	}
	_, err := mbTransact(conn, pdu)
	return err
}

func encodePoint(p DevicePoint, value float64) ([]uint16, bool, error) {
	if p.Function == "coil" {
		return nil, value != 0, nil
	}
	v := value / p.Scale
	switch p.Type {
	case "int16":
		r := uint16(int16(v))
		return []uint16{encode16(r, p.ByteOrder)}, false, nil
	case "uint16":
		return []uint16{encode16(uint16(v), p.ByteOrder)}, false, nil
	case "int32", "uint32", "float32":
		var raw uint32
		switch p.Type {
		case "int32":
			raw = uint32(int32(v))
		case "uint32":
			raw = uint32(v)
		case "float32":
			raw = math.Float32bits(float32(v))
		}
		r0, r1 := encode32(raw, p.ByteOrder, p.WordOrder)
		return []uint16{r0, r1}, false, nil
	case "float64":
		bits := math.Float64bits(v)
		r0, r1 := encode32(uint32(bits>>32), p.ByteOrder, p.WordOrder)
		r2, r3 := encode32(uint32(bits), p.ByteOrder, p.WordOrder)
		return []uint16{r0, r1, r2, r3}, false, nil
	}
	return nil, false, errors.New("unsupported type " + p.Type)
}

func (a *API) writePointValue(w http.ResponseWriter, r *http.Request) {
	var in struct {
		PointID string  `json:"pointId"`
		Value   float64 `json:"value"`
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
	if p.DeviceID != r.PathValue("id") {
		writeErr(w, 400, "E_POINT", "point not in device")
		return
	}
	d, err := a.deviceByID(p.DeviceID)
	if err != nil {
		writeErr(w, 404, "E_DEVICE", "device not found")
		return
	}
	host, port, ok := splitAddr(d.Address)
	if !ok {
		writeErr(w, 400, "E_DEVICE", "bad address")
		return
	}
	conn, err := net.DialTimeout("tcp", host+":"+port, 2*time.Second)
	if err != nil {
		writeJSON(w, 200, map[string]any{"ok": false, "error": err.Error()})
		return
	}
	defer conn.Close()
	_ = conn.SetDeadline(time.Now().Add(2 * time.Second))
	regs, coil, err := encodePoint(p, in.Value)
	if err != nil {
		writeErr(w, 400, "E_VALUE", err.Error())
		return
	}
	if p.Function == "coil" {
		err = mbWriteCoil(conn, uint16(p.Address), coil)
	} else if p.Function == "holding" {
		err = mbWriteRegs(conn, uint16(p.Address), regs)
	} else {
		writeErr(w, 400, "E_WRITE", "只有 coil/holding 可写")
		return
	}
	if err != nil {
		writeJSON(w, 200, map[string]any{"ok": false, "error": err.Error()})
		return
	}
	writeJSON(w, 200, map[string]any{"ok": true})
}
