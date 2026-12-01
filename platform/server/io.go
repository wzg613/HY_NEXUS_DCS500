package server

import (
	"encoding/binary"
	"errors"
	"math"
	"net"
	"net/http"
	"strings"
	"time"
)

type IoSide struct {
	DI []bool    `json:"di"`
	DO []bool    `json:"do"`
	AI []float64 `json:"ai"`
	AO []float64 `json:"ao"`
	TS string    `json:"ts"`
}

func readIO() (IoSide, error) {
	conn, err := net.DialTimeout("tcp", modbusAddr(), 1500*time.Millisecond)
	if err != nil {
		return IoSide{}, err
	}
	defer conn.Close()
	_ = conn.SetDeadline(time.Now().Add(2 * time.Second))
	coils, err := mbReadCoils(conn, 0, 32)
	if err != nil {
		return IoSide{}, err
	}
	ai, err := mbReadRegs(conn, 4, 16)
	if err != nil {
		return IoSide{}, err
	}
	ao, err := mbReadRegs(conn, 3, 16)
	if err != nil {
		return IoSide{}, err
	}
	out := IoSide{DI: coils[:16], DO: coils[16:32], TS: time.Now().Format(time.RFC3339)}
	for i := 0; i < 8; i++ {
		out.AI = append(out.AI, regsFloat(ai[i*2], ai[i*2+1]))
	}
	for i := 0; i < 8; i++ {
		out.AO = append(out.AO, regsFloat(ao[i*2], ao[i*2+1]))
	}
	return out, nil
}

func mbTransact(conn net.Conn, pdu []byte) ([]byte, error) {
	header := make([]byte, 7)
	binary.BigEndian.PutUint16(header[0:2], 1)
	binary.BigEndian.PutUint16(header[4:6], uint16(len(pdu)+1))
	if _, err := conn.Write(append(header, pdu...)); err != nil {
		return nil, err
	}
	resp := make([]byte, 7)
	if _, err := readFull(conn, resp); err != nil {
		return nil, err
	}
	n := int(binary.BigEndian.Uint16(resp[4:6]))
	body := make([]byte, n-1)
	if _, err := readFull(conn, body); err != nil {
		return nil, err
	}
	if len(body) == 0 {
		return nil, errors.New("modbus: empty")
	}
	if body[0]&0x80 != 0 {
		return nil, errors.New("modbus exception")
	}
	return body, nil
}

func readFull(conn net.Conn, b []byte) (int, error) {
	got := 0
	for got < len(b) {
		n, err := conn.Read(b[got:])
		got += n
		if err != nil {
			return got, err
		}
	}
	return got, nil
}

func mbReadCoils(conn net.Conn, start, qty uint16) ([]bool, error) {
	body, err := mbTransact(conn, []byte{1, byte(start >> 8), byte(start), byte(qty >> 8), byte(qty)})
	if err != nil {
		return nil, err
	}
	if len(body) < 2 {
		return nil, errors.New("modbus: short coils")
	}
	n := int(body[1])
	out := make([]bool, qty)
	for i := 0; i < int(qty); i++ {
		out[i] = body[2+i/8]&(1<<uint(i%8)) != 0
	}
	_ = n
	return out, nil
}

func mbReadRegs(conn net.Conn, fc byte, qty uint16) ([]uint16, error) {
	body, err := mbTransact(conn, []byte{fc, 0, 0, byte(qty >> 8), byte(qty)})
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

func regsFloat(hi, lo uint16) float64 {
	return float64(math.Float32frombits(uint32(hi)<<16 | uint32(lo)))
}

func pointValue(io IoSide, name string) (float64, bool) {
	if len(name) < 3 {
		return 0, false
	}
	idx := int(name[2] - '0')
	switch name[:2] {
	case "DI":
		if idx < len(io.DI) && io.DI[idx] {
			return 1, true
		}
		if idx < len(io.DI) {
			return 0, true
		}
	case "DO":
		if idx < len(io.DO) && io.DO[idx] {
			return 1, true
		}
		if idx < len(io.DO) {
			return 0, true
		}
	case "AI":
		if idx < len(io.AI) {
			return io.AI[idx], true
		}
	case "AO":
		if idx < len(io.AO) {
			return io.AO[idx], true
		}
	}
	return 0, false
}

func (a *API) onlineProject(w http.ResponseWriter, r *http.Request) {
	pous, err := a.store.ListPous(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	type row struct {
		Name    string  `json:"name"`
		Type    string  `json:"type"`
		Scope   string  `json:"scope"`
		Binding string  `json:"binding"`
		Value   float64 `json:"value"`
		OK      bool    `json:"ok"`
		Quality string  `json:"quality"`
	}
	out := []row{}
	io, ioErr := readIO()
	ts := ""
	if ioErr == nil {
		ts = io.TS
	}
	for _, p := range pous {
		vars, _ := a.store.ListVariables(p.ID)
		for _, v := range vars {
			row := row{Name: v.Name, Type: v.Type, Scope: v.Scope, Binding: v.Binding}
			if strings.HasPrefix(v.Binding, "dev:") {
				parts := strings.Split(v.Binding, ":")
				if len(parts) == 3 {
					if val, ok := a.acq.PointValue(parts[1], parts[2]); ok && val.OK {
						row.Value, row.OK, row.Quality = val.Value, true, "good"
						if v.Target != "" && a.acq.WriteError(v.ID) != "" {
							row.Quality = "write-failed"
						}
					} else if ok {
						row.Quality = "bad-device"
					} else {
						row.Quality = "unreachable"
					}
				} else {
					row.Quality = "bad-point"
				}
			} else if v.Binding == "" {
				row.Quality = "unbound"
			} else if ioErr != nil {
				row.Quality = "unreachable"
			} else if val, ok := pointValue(io, v.Binding); !ok {
				row.Quality = "bad-point"
			} else {
				row.Value, row.OK, row.Quality = val, true, "good"
			}
			out = append(out, row)
		}
	}
	if ioErr != nil {
		ts = ""
	}
	writeJSON(w, 200, map[string]any{"variables": out, "ts": ts, "error": func() string {
		if ioErr != nil {
			return ioErr.Error()
		}
		return ""
	}()})
}
