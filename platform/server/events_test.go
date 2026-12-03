package server

import "testing"

func TestEventLog(t *testing.T) {
	s, _ := Open(t.TempDir() + "/evt.db")
	defer s.Close()
	p, _ := s.CreateProject(Project{Name: "p"})
	s.LogEvent(p.ID, "compile", "info", "ok")
	s.LogEvent(p.ID, "download", "warn", "retry")
	list, err := s.ListEvents(p.ID, 10)
	if err != nil || len(list) != 2 {
		t.Fatalf("%v %v", list, err)
	}
}
