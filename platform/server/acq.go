package server

import (
	"net"
	"sync"
	"time"
)

type AcqValue struct {
	Value float64 `json:"value"`
	OK    bool    `json:"ok"`
	Error string  `json:"error,omitempty"`
}

type Acquirer struct {
	store   *Store
	mu      sync.RWMutex
	values  map[string]map[string]AcqValue
	updated map[string]time.Time
	stop    chan struct{}
}

func NewAcquirer(store *Store) *Acquirer {
	a := &Acquirer{store: store, values: map[string]map[string]AcqValue{}, updated: map[string]time.Time{}, stop: make(chan struct{})}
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
	devices, err := a.store.ListAllDevices()
	if err != nil {
		return
	}
	for _, d := range devices {
		points, err := a.store.ListPoints(d.ID)
		if err != nil || len(points) == 0 {
			continue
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
		for _, p := range points {
			v, err := readPoint(conn, p)
			if err != nil {
				vals[p.ID] = AcqValue{Error: err.Error()}
			} else {
				vals[p.ID] = AcqValue{Value: v, OK: true}
			}
		}
		conn.Close()
		a.set(d.ID, vals)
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
