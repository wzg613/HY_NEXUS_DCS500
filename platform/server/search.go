package server

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"net/http"
	"regexp"
	"strings"
)

type SearchHit struct {
	Kind    string `json:"kind"` // variable/tag/pou/code
	ID      string `json:"id,omitempty"`
	Name    string `json:"name"`
	Type    string `json:"type,omitempty"`
	PouID   string `json:"pouId,omitempty"`
	PouName string `json:"pouName,omitempty"`
	Line    int    `json:"line,omitempty"`
	Text    string `json:"text,omitempty"`
}

func (a *API) searchProject(w http.ResponseWriter, r *http.Request) {
	q := strings.TrimSpace(r.URL.Query().Get("q"))
	if q == "" {
		writeErr(w, 400, "E_SEARCH", "q required")
		return
	}
	projectID := r.PathValue("id")
	pous, _ := a.store.ListPous(projectID)
	tags, _ := a.store.ListTags(projectID)
	hits := []SearchHit{}
	needle := strings.ToLower(q)
	for _, p := range pous {
		if strings.Contains(strings.ToLower(p.Name), needle) {
			hits = append(hits, SearchHit{Kind: "pou", ID: p.ID, Name: p.Name, Type: p.Kind, PouID: p.ID, PouName: p.Name})
		}
		vars, _ := a.store.ListVariables(p.ID)
		for _, v := range vars {
			if strings.Contains(strings.ToLower(v.Name), needle) {
				hits = append(hits, SearchHit{Kind: "variable", ID: v.ID, Name: v.Name, Type: v.Type, PouID: p.ID, PouName: p.Name})
			}
		}
		lines := strings.Split(p.Body, "\n")
		re := regexp.MustCompile(`(?i)\b` + regexp.QuoteMeta(q) + `\b`)
		for i, line := range lines {
			if re.MatchString(line) {
				hits = append(hits, SearchHit{Kind: "code", Name: q, PouID: p.ID, PouName: p.Name, Line: i + 1, Text: strings.TrimSpace(line)})
				if len(hits) > 200 {
					break
				}
			}
		}
	}
	for _, t := range tags {
		if strings.Contains(strings.ToLower(t.Name), needle) {
			hits = append(hits, SearchHit{Kind: "tag", ID: t.ID, Name: t.Name, Type: t.Type})
		}
	}
	writeJSON(w, 200, map[string]any{"query": q, "hits": hits})
}

func (a *API) renameSymbol(w http.ResponseWriter, r *http.Request) {
	var in struct {
		Kind    string `json:"kind"`
		ID      string `json:"id"`
		NewName string `json:"newName"`
	}
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	newName := strings.TrimSpace(in.NewName)
	if !regexp.MustCompile(`^[A-Za-z_][A-Za-z0-9_]*$`).MatchString(newName) {
		writeErr(w, 400, "E_RENAME", "invalid identifier")
		return
	}
	projectID := r.PathValue("id")
	pous, _ := a.store.ListPous(projectID)
	old := ""
	switch in.Kind {
	case "pou":
		p, err := a.store.GetPou(in.ID)
		if err != nil || p.ProjectID != projectID {
			writeErr(w, 404, "E_POU", "pou not found")
			return
		}
		old = p.Name
		for _, x := range pous {
			if x.Name == newName && x.ID != p.ID {
				writeErr(w, 400, "E_RENAME", "name already used")
				return
			}
		}
		if _, err := a.store.db.Exec(`UPDATE pous SET name=? WHERE id=?`, newName, p.ID); err != nil {
			writeErr(w, 500, "E_DB", err.Error())
			return
		}
	case "variable":
		v, err := a.store.GetVariable(in.ID)
		if err != nil || v.ProjectID != projectID {
			writeErr(w, 404, "E_VAR", "variable not found")
			return
		}
		p, err := a.store.GetPou(v.PouID)
		if err != nil {
			writeErr(w, 404, "E_POU", "pou not found")
			return
		}
		old = v.Name
		vars, _ := a.store.ListVariables(v.PouID)
		for _, x := range vars {
			if x.ID != v.ID && x.Name == newName {
				writeErr(w, 400, "E_RENAME", "name already used")
				return
			}
		}
		body := regexp.MustCompile(`\b`+regexp.QuoteMeta(old)+`\b`).ReplaceAllString(p.Body, newName)
		sum := sha256.Sum256([]byte(body))
		if _, err := a.store.db.Exec(`UPDATE pous SET body=?, checksum=? WHERE id=?`, body, hex.EncodeToString(sum[:]), p.ID); err != nil {
			writeErr(w, 500, "E_DB", err.Error())
			return
		}
		if _, err := a.store.db.Exec(`UPDATE variables SET name=? WHERE id=?`, newName, v.ID); err != nil {
			writeErr(w, 500, "E_DB", err.Error())
			return
		}
		writeJSON(w, 200, map[string]any{"ok": true, "old": old, "new": newName})
		return
	case "tag":
		tags, _ := a.store.ListTags(projectID)
		for _, t := range tags {
			if t.ID != in.ID && t.Name == newName {
				writeErr(w, 400, "E_RENAME", "name already used")
				return
			}
			if t.ID == in.ID {
				old = t.Name
			}
		}
		if old == "" {
			writeErr(w, 404, "E_TAG", "tag not found")
			return
		}
		if _, err := a.store.db.Exec(`UPDATE global_tags SET name=? WHERE id=?`, newName, in.ID); err != nil {
			writeErr(w, 500, "E_DB", err.Error())
			return
		}
	default:
		writeErr(w, 400, "E_RENAME", "unsupported kind (pou/tag)")
		return
	}
	re := regexp.MustCompile(`\b` + regexp.QuoteMeta(old) + `\b`)
	for _, p := range pous {
		body := re.ReplaceAllString(p.Body, newName)
		if body == p.Body {
			continue
		}
		sum := sha256.Sum256([]byte(body))
		_, _ = a.store.db.Exec(`UPDATE pous SET body=?, checksum=? WHERE id=?`, body, hex.EncodeToString(sum[:]), p.ID)
	}
	writeJSON(w, 200, map[string]any{"ok": true, "old": old, "new": newName})
}
