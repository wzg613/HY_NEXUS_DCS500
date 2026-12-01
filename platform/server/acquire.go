package server

import (
	"encoding/binary"
	"errors"
	"math"
	"net"
	"net/http"
	"time"
)

type PointValue struct {
	ID     string  `json:"id"`
	Name   string  `json:"name"`
	Value  float64 `json:"value"`
	OK     bool    `json:"ok"`
	Forced bool    `json:"forced"`
	Error  string  `json:"error,omitempty"`
}

func mbReadRegsAt(conn net.Conn, fc byte, start, qty uint16) ([]uint16, error) {
	body, err := mbTransact(conn, []byte{fc, byte(start >> 8), byte(start), byte(qty >> 8), byte(qty)})
	if err != nil {
		return nil, err
	}
	if len(body) < 1+int(qty)*2 {
		return nil, errors.New("modbus: short regs")
	}
	out := make([]uint16, qty)
	for i := 0; i < int(qty); i++ {
		out[i] = binary.BigEndian.Uint16(body[2+i*2:])
	}
	return out, nil
}

func mbReadCoilsAt(conn net.Conn, fc byte, start, qty uint16) ([]bool, error) {
	body, err := mbTransact(conn, []byte{fc, byte(start >> 8), byte(start), byte(qty >> 8), byte(qty)})
	if err != nil {
		return nil, err
	}
	if len(body) < 2 {
		return nil, errors.New("modbus: short coils")
	}
	out := make([]bool, qty)
	for i := 0; i < int(qty); i++ {
		out[i] = body[2+i/8]&(1<<uint(i%8)) != 0
	}
	return out, nil
}

func readPoint(conn net.Conn, p DevicePoint) (float64, error) {
	switch p.Function {
	case "coil", "discrete":
		fc := byte(1)
		if p.Function == "discrete" {
			fc = 2
		}
		bits, err := mbReadCoilsAt(conn, fc, uint16(p.Address), 1)
		if err != nil {
			return 0, err
		}
		if bits[0] {
			return 1, nil
		}
		return 0, nil
	case "holding", "input":
		fc := byte(3)
		if p.Function == "input" {
			fc = 4
		}
		qty := uint16(1)
		switch p.Type {
		case "int32", "uint32", "float32":
			qty = 2
		case "float64":
			qty = 4
		}
		regs, err := mbReadRegsAt(conn, fc, uint16(p.Address), qty)
		if err != nil {
			return 0, err
		}
		var v float64
		switch p.Type {
		case "int16":
			v = float64(int16(regs[0]))
		case "uint16":
			v = float64(regs[0])
		case "int32":
			v = float64(int32(uint32(regs[0])<<16 | uint32(regs[1])))
		case "uint32":
			v = float64(uint32(regs[0])<<16 | uint32(regs[1]))
		case "float32":
			v = float64(math.Float32frombits(uint32(regs[0])<<16 | uint32(regs[1])))
		case "float64":
			if len(regs) < 4 {
				return 0, errors.New("float64 needs 2 registers")
			}
			bits := uint64(regs[0])<<48 | uint64(regs[1])<<32 | uint64(regs[2])<<16 | uint64(regs[3])
			v = math.Float64frombits(bits)
		default:
			return 0, errors.New("unsupported type " + p.Type)
		}
		return v * p.Scale, nil
	}
	return 0, errors.New("unsupported function " + p.Function)
}

func (a *API) deviceValues(w http.ResponseWriter, r *http.Request) {
	d, err := a.deviceByID(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "device not found")
		return
	}
	points, err := a.store.ListPoints(d.ID)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	vals, ts := a.acq.Snapshot(d.ID)
	out := make([]PointValue, 0, len(points))
	for _, p := range points {
		pv := PointValue{ID: p.ID, Name: p.Name}
		if v, ok := vals[p.ID]; ok {
			pv.Value, pv.OK, pv.Error = v.Value, v.OK, v.Error
		} else {
			pv.Error = "waiting for scan"
		}
		if _, f := a.acq.Forced(d.ID, p.ID); f {
			pv.Forced = true
		}
		out = append(out, pv)
	}
	t := ""
	if !ts.IsZero() {
		t = ts.Format(time.RFC3339)
	}
	writeJSON(w, 200, map[string]any{"points": out, "ts": t})
}

func splitAddr(addr string) (string, string, bool) {
	for i := len(addr) - 1; i >= 0; i-- {
		if addr[i] == ':' {
			return addr[:i], addr[i+1:], true
		}
	}
	return "", "", false
}

func decode16(r uint16, byteOrder string) uint16 {
	if byteOrder == "BA" {
		return r<<8 | r>>8
	}
	return r
}

func decode32(r0, r1 uint16, byteOrder, wordOrder string) uint32 {
	if wordOrder == "BA" {
		r0, r1 = r1, r0
	}
	r0 = decode16(r0, byteOrder)
	r1 = decode16(r1, byteOrder)
	return uint32(r0)<<16 | uint32(r1)
}

func encode16(v uint16, byteOrder string) uint16 { return decode16(v, byteOrder) }

func encode32(v uint32, byteOrder, wordOrder string) (uint16, uint16) {
	r0 := encode16(uint16(v>>16), byteOrder)
	r1 := encode16(uint16(v), byteOrder)
	if wordOrder == "BA" {
		r0, r1 = r1, r0
	}
	return r0, r1
}
