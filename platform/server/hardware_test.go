package server

import "testing"

func TestDeviceModules(t *testing.T) {
	s, _ := Open(t.TempDir() + "/hw.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	d, _ := s.CreateDevice(Device{ProjectID: p.ID, Name: "plc", Type: "modbus-tcp", Protocol: "modbus-tcp", Address: "127.0.0.1:502"})
	m, err := s.CreateModule(DeviceModule{DeviceID: d.ID, Slot: 1, Name: "DI16", Type: "DI16"})
	if err != nil {
		t.Fatal(err)
	}
	list, err := s.ListModules(d.ID)
	if err != nil || len(list) != 1 || list[0].Slot != 1 {
		t.Fatalf("%+v %v", list, err)
	}
	m.Slot = 2
	if _, err := s.UpdateModule(m); err != nil {
		t.Fatal(err)
	}
	if err := s.DeleteModule(m.ID); err != nil {
		t.Fatal(err)
	}
}
