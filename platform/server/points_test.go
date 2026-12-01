package server

import "testing"

func TestDevicePoints(t *testing.T) {
	s, _ := Open(t.TempDir() + "/p.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	d, _ := s.CreateDevice(Device{ProjectID: p.ID, Name: "plc", Type: "modbus-tcp", Protocol: "modbus-tcp", Address: "127.0.0.1:1502"})
	pt, err := s.CreatePoint(DevicePoint{DeviceID: d.ID, Name: "temp", Function: "holding", Address: 0, Type: "float32", Scale: 1, Unit: "C"})
	if err != nil {
		t.Fatal(err)
	}
	list, err := s.ListPoints(d.ID)
	if err != nil || len(list) != 1 || list[0].Name != "temp" {
		t.Fatalf("%+v %v", list, err)
	}
	pt.Scale = 0.1
	if _, err := s.UpdatePoint(pt); err != nil {
		t.Fatal(err)
	}
	list, _ = s.ListPoints(d.ID)
	if list[0].Scale != 0.1 {
		t.Fatalf("%+v", list)
	}
}
