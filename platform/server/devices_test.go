package server

import "testing"

func TestDevicesCRUD(t *testing.T) {
	s, _ := Open(t.TempDir() + "/d.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	d, err := s.CreateDevice(Device{ProjectID: p.ID, Name: "plc1", Type: "modbus-tcp", Protocol: "modbus-tcp", Address: "192.168.1.10:502"})
	if err != nil {
		t.Fatal(err)
	}
	list, err := s.ListDevices(p.ID)
	if err != nil || len(list) != 1 || list[0].Name != "plc1" {
		t.Fatalf("%+v %v", list, err)
	}
	d.Name = "plc1-renamed"
	if _, err := s.UpdateDevice(d); err != nil {
		t.Fatal(err)
	}
	list, _ = s.ListDevices(p.ID)
	if list[0].Name != "plc1-renamed" {
		t.Fatalf("%+v", list)
	}
	if err := s.DeleteDevice(d.ID); err != nil {
		t.Fatal(err)
	}
}
