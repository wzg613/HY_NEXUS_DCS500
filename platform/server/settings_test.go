package server

import "testing"

func TestSettingsAndTrim(t *testing.T) {
	s, _ := Open(t.TempDir() + "/s.db")
	defer s.Close()
	d := s.GetSettings()
	if d.VersionKeep != 20 || !d.AutoSnapshot {
		t.Fatalf("%+v", d)
	}
	if err := s.SetSettings(Settings{VersionKeep: 3, AutoSnapshot: false, CleanupDays: 7}); err != nil {
		t.Fatal(err)
	}
	g := s.GetSettings()
	if g.VersionKeep != 3 || g.AutoSnapshot || g.CleanupDays != 7 {
		t.Fatalf("%+v", g)
	}
	p, _ := s.CreateProject(Project{Name: "p"})
	for i := 0; i < 5; i++ {
		_, _ = s.SaveVersion(p.ID, "v", []byte("{}"))
	}
	s.TrimVersions(p.ID, g.VersionKeep, g.CleanupDays)
	list, _ := s.ListVersions(p.ID)
	if len(list) != 3 {
		t.Fatalf("got %d", len(list))
	}
}
