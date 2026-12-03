package server

import (
	"encoding/json"
	"testing"
)

func TestExportImportModules(t *testing.T) {
	s, _ := Open(t.TempDir() + "/ex.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	d, _ := s.CreateDevice(Device{ProjectID: p.ID, Name: "plc", Type: "modbus-tcp", Protocol: "modbus-tcp", Address: "127.0.0.1:502"})
	_, _ = s.CreateModule(DeviceModule{DeviceID: d.ID, Slot: 1, Name: "DI16", Type: "DI16", Params: `{"range":"24V"}`})
	api := NewAPI(s)
	exp, err := api.buildExport(p.ID)
	if err != nil {
		t.Fatal(err)
	}
	if len(exp.Modules) != 1 {
		t.Fatalf("modules=%d", len(exp.Modules))
	}
	in := ProjectExport{Project: Project{Name: "copy"}, Devices: exp.Devices, Modules: exp.Modules}
	np, err := api.importProjectData(in)
	if err != nil {
		t.Fatal(err)
	}
	list, err := s.ListModules(d.ID)
	if err != nil || len(list) != 1 {
		t.Fatalf("orig %v %v", list, err)
	}
	devs, _ := s.ListDevices(np.ID)
	ml, _ := s.ListModules(devs[0].ID)
	if len(ml) != 1 || ml[0].Params != `{"range":"24V"}` {
		b, _ := json.Marshal(ml)
		t.Fatalf("%s", b)
	}
}
