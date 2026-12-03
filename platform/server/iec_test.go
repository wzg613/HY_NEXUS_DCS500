package server

import "testing"

func TestTasksAndTags(t *testing.T) {
	s, _ := Open(t.TempDir() + "/iec.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	pou, _ := s.CreatePou(Pou{ProjectID: p.ID, Name: "Main", Kind: "PROGRAM", Language: "ST"})
	task, err := s.CreateTask(Task{ProjectID: p.ID, Name: "MainTask", Kind: "cyclic", IntervalMs: 100, Priority: 1, ProgramID: pou.ID, Enabled: true})
	if err != nil {
		t.Fatal(err)
	}
	list, err := s.ListTasks(p.ID)
	if err != nil || len(list) != 1 || list[0].ProgramID != pou.ID {
		t.Fatalf("%+v %v", list, err)
	}
	task.IntervalMs = 50
	if _, err := s.UpdateTask(task); err != nil {
		t.Fatal(err)
	}
	list, _ = s.ListTasks(p.ID)
	if list[0].IntervalMs != 50 {
		t.Fatalf("%+v", list)
	}

	tag, err := s.CreateTag(GlobalTag{ProjectID: p.ID, Name: "Start", Type: "BOOL", Address: "%IX0.0", ReadOnly: false})
	if err != nil {
		t.Fatal(err)
	}
	tags, err := s.ListTags(p.ID)
	if err != nil || len(tags) != 1 || tags[0].Name != "Start" {
		t.Fatalf("%+v %v", tags, err)
	}
	tag.Comment = "start button"
	if _, err := s.UpdateTag(tag); err != nil {
		t.Fatal(err)
	}
	if err := s.DeleteTag(tag.ID); err != nil {
		t.Fatal(err)
	}
}

func TestPouInstanceOf(t *testing.T) {
	s, _ := Open(t.TempDir() + "/fb.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	fb, _ := s.CreatePou(Pou{ProjectID: p.ID, Name: "Motor", Kind: "FUNCTION_BLOCK", Language: "ST"})
	db, err := s.CreatePou(Pou{ProjectID: p.ID, Name: "Motor_1", Kind: "INSTANCE_DB", Language: "ST", InstanceOf: fb.ID})
	if err != nil {
		t.Fatal(err)
	}
	got, err := s.GetPou(db.ID)
	if err != nil || got.InstanceOf != fb.ID {
		t.Fatalf("%+v %v", got, err)
	}
}
