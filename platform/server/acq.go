package server

import (
	"math"
	"net"
	"os"
	"strings"
	"sync"
	"time"
)

type AcqValue struct {
	Value float64 `json:"value"`
	OK    bool    `json:"ok"`
	Error string  `json:"error,omitempty"`
}

type Acquirer struct {
	store     *Store
	mu        sync.RWMutex
	values    map[string]map[string]AcqValue
	updated   map[string]time.Time
	force     map[string]map[string]float64
	writeErr  map[string]string
	writeFail map[string]int
	stop      chan struct{}
	stats     AcqStats
	alarmOn   map[string]bool
	lastHist  time.Time
	trimHist  time.Time
}

type AcqStats struct {
	LastScan time.Time `json:"lastScan"`
	ScanMs   int64     `json:"scanMs"`
	Devices  int       `json:"devices"`
	Points   int       `json:"points"`
	Values   int       `json:"values"`
}

func NewAcquirer(store *Store) *Acquirer {
	a := &Acquirer{store: store, values: map[string]map[string]AcqValue{}, updated: map[string]time.Time{}, force: map[string]map[string]float64{}, writeErr: map[string]string{}, writeFail: map[string]int{}, alarmOn: map[string]bool{}, stop: make(chan struct{})}
	if f, err := store.ListForces(); err == nil {
		a.force = f
	}
	go a.loop()
	return a
}

func (a *Acquirer) loop() {
	t := time.NewTicker(time.Second)
	defer t.Stop()
	for {
		select {
		case <-a.stop:
			return
		case <-t.C:
			a.scan()
		}
	}
}

func (a *Acquirer) scan() {
	start := time.Now()
	devices, err := a.store.ListAllDevices()
	if err != nil {
		return
	}
	var nPoints, nValues int
	for _, d := range devices {
		points, err := a.store.ListPoints(d.ID)
		if err != nil || len(points) == 0 {
			continue
		}
		for i := range points {
			applyDefaults(d, &points[i])
		}
		vals := map[string]AcqValue{}
		host, port, ok := splitAddr(d.Address)
		if !ok {
			for _, p := range points {
				vals[p.ID] = AcqValue{Error: "bad address"}
			}
			a.set(d.ID, vals)
			continue
		}
		conn, derr := net.DialTimeout("tcp", host+":"+port, time.Second)
		if derr != nil {
			for _, p := range points {
				vals[p.ID] = AcqValue{Error: derr.Error()}
			}
			a.set(d.ID, vals)
			continue
		}
		_ = conn.SetDeadline(time.Now().Add(time.Second))
		a.mu.RLock()
		forced := a.force[d.ID]
		a.mu.RUnlock()
		for _, p := range points {
			if forced != nil {
				if fv, ok := forced[p.ID]; ok {
					vals[p.ID] = AcqValue{Value: fv, OK: true}
					continue
				}
			}
			v, err := readPoint(conn, p)
			if err != nil {
				vals[p.ID] = AcqValue{Error: err.Error()}
			} else {
				vals[p.ID] = AcqValue{Value: v, OK: true}
			}
		}
		conn.Close()
		nPoints += len(points)
		for _, v := range vals {
			if v.OK {
				nValues++
			}
		}
		a.set(d.ID, vals)
	}
	a.mu.Lock()
	a.stats = AcqStats{LastScan: time.Now(), ScanMs: time.Since(start).Milliseconds(), Devices: len(devices), Points: nPoints, Values: nValues}
	a.mu.Unlock()
	a.pushToController()
	a.sampleHistory(devices)
}

func (a *Acquirer) pushToController() {
	vars, err := a.store.ListAllVariables()
	if err != nil {
		return
	}
	conn, err := net.DialTimeout("tcp", controllerModbusAddr(), time.Second)
	if err != nil {
		return
	}
	defer conn.Close()
	_ = conn.SetDeadline(time.Now().Add(time.Second))
	for _, v := range vars {
		if v.Scope != "VAR_INPUT" || !strings.HasPrefix(v.Binding, "dev:") || v.Target == "" {
			continue
		}
		parts := strings.Split(v.Binding, ":")
		if len(parts) != 3 {
			continue
		}
		val, ok := a.PointValue(parts[1], parts[2])
		if !ok || !val.OK {
			continue
		}
		_ = writeControllerPoint(conn, v.Target, val.Value)
	}
}

func (a *Acquirer) set(deviceID string, vals map[string]AcqValue) {
	a.mu.Lock()
	a.values[deviceID] = vals
	a.updated[deviceID] = time.Now()
	a.mu.Unlock()
}

func (a *Acquirer) Snapshot(deviceID string) (map[string]AcqValue, time.Time) {
	a.mu.RLock()
	defer a.mu.RUnlock()
	out := map[string]AcqValue{}
	for k, v := range a.values[deviceID] {
		out[k] = v
	}
	return out, a.updated[deviceID]
}

func (a *Acquirer) PointValue(deviceID, pointID string) (AcqValue, bool) {
	a.mu.RLock()
	defer a.mu.RUnlock()
	m := a.values[deviceID]
	if m == nil {
		return AcqValue{}, false
	}
	v, ok := m[pointID]
	return v, ok
}

func (s *Store) ListAllVariables() ([]Variable, error) {
	rows, err := s.db.Query(`SELECT id,project_id,COALESCE(pou_id,''),name,type,scope,COALESCE(init,''),retain,COALESCE(comment,''),COALESCE(binding,''),COALESCE(target,''),constant FROM variables`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Variable{}
	for rows.Next() {
		var v Variable
		var retain, cst int
		if err := rows.Scan(&v.ID, &v.ProjectID, &v.PouID, &v.Name, &v.Type, &v.Scope, &v.Init, &retain, &v.Comment, &v.Binding, &v.Target, &cst); err != nil {
			return nil, err
		}
		v.Retain = retain != 0
		v.Constant = cst != 0
		out = append(out, v)
	}
	return out, rows.Err()
}

func controllerModbusAddr() string {
	if v := os.Getenv("NEXUS_CTRL_MODBUS"); v != "" {
		return v
	}
	return "127.0.0.1:1502"
}

func writeControllerPoint(conn net.Conn, target string, value float64) error {
	if len(target) < 3 {
		return nil
	}
	idx := int(target[2] - '0')
	switch target[:2] {
	case "DO":
		return mbWriteCoil(conn, uint16(16+idx), value != 0)
	case "AO":
		bits := math.Float32bits(float32(value))
		r0, r1 := encode32(bits, "AB", "AB")
		return mbWriteRegs(conn, uint16(idx*2), []uint16{r0, r1})
	}
	return nil
}

func (a *Acquirer) ReloadForces() {
	m := a.store.LoadForces()
	a.mu.Lock()
	a.force = m
	a.mu.Unlock()
}

func (a *Acquirer) SetForce(deviceID, pointID string, value float64) {
	a.mu.Lock()
	if a.force[deviceID] == nil {
		a.force[deviceID] = map[string]float64{}
	}
	a.force[deviceID][pointID] = value
	a.mu.Unlock()
}

func (a *Acquirer) ClearForce(deviceID, pointID string) {
	a.mu.Lock()
	if m := a.force[deviceID]; m != nil {
		delete(m, pointID)
	}
	a.mu.Unlock()
}

func (a *Acquirer) Forced(deviceID, pointID string) (float64, bool) {
	a.mu.RLock()
	defer a.mu.RUnlock()
	m := a.force[deviceID]
	if m == nil {
		return 0, false
	}
	v, ok := m[pointID]
	return v, ok
}

func applyDefaults(d Device, p *DevicePoint) {
	if p.ByteOrder == "" {
		p.ByteOrder = orderOrDefault(d.ByteOrder)
	}
	if p.WordOrder == "" {
		p.WordOrder = orderOrDefault(d.WordOrder)
	}
}

func (a *Acquirer) Stats() AcqStats {
	a.mu.RLock()
	defer a.mu.RUnlock()
	return a.stats
}

func (a *Acquirer) WriteFailures(variableID string) int {
	a.mu.RLock()
	defer a.mu.RUnlock()
	return a.writeFail[variableID]
}

func (a *Acquirer) WriteError(variableID string) string {
	a.mu.RLock()
	defer a.mu.RUnlock()
	return a.writeErr[variableID]
}

func (a *Acquirer) sampleHistory(devices []Device) {
	if time.Since(a.lastHist) < historyInterval() {
		return
	}
	a.lastHist = time.Now()
	for _, d := range devices {
		vals, _ := a.Snapshot(d.ID)
		for pid, v := range vals {
			q := "bad"
			if v.OK {
				q = "good"
			}
			a.store.AddHistory(d.ID, pid, v.Value, q)
		}
	}
	if time.Since(a.trimHist) > 10*time.Minute {
		a.trimHist = time.Now()
		a.store.TrimHistory(time.Now().Add(-24 * time.Hour))
	}
}
