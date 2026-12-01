package server

import "strings"

func (s *Store) orderedLibrarySources(projectID string) []string {
	libs, err := s.ListLibraries(projectID)
	if err != nil {
		return nil
	}
	byName := map[string]Library{}
	for _, l := range libs {
		byName[l.Name] = l
	}
	seen := map[string]bool{}
	var out []string
	var visit func(name string)
	visit = func(name string) {
		if seen[name] {
			return
		}
		seen[name] = true
		l, ok := byName[name]
		if !ok {
			return
		}
		for _, dep := range l.Dependencies {
			dn := strings.SplitN(dep, "@", 2)[0]
			visit(dn)
		}
		if strings.TrimSpace(l.Content) != "" {
			out = append(out, l.Content)
		}
	}
	for _, l := range libs {
		visit(l.Name)
	}
	return out
}

func (s *Store) orderedLibraries(projectID string) []Library {
	libs, err := s.ListLibraries(projectID)
	if err != nil {
		return nil
	}
	byName := map[string]Library{}
	for _, l := range libs {
		byName[l.Name] = l
	}
	seen := map[string]bool{}
	var out []Library
	var visit func(string)
	visit = func(name string) {
		if seen[name] {
			return
		}
		seen[name] = true
		l, ok := byName[name]
		if !ok {
			return
		}
		for _, dep := range l.Dependencies {
			visit(strings.SplitN(dep, "@", 2)[0])
		}
		out = append(out, l)
	}
	for _, l := range libs {
		visit(l.Name)
	}
	return out
}
