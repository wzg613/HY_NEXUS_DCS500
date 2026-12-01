package server

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"net/http"
)

type User struct {
	ID       string `json:"id"`
	Username string `json:"username"`
	Role     string `json:"role"`
	Password string `json:"password,omitempty"`
}

func (s *Store) ListUsers() ([]User, error) {
	rows, err := s.db.Query(`SELECT id,username,role FROM users ORDER BY username`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []User{}
	for rows.Next() {
		var u User
		if err := rows.Scan(&u.ID, &u.Username, &u.Role); err != nil {
			return nil, err
		}
		out = append(out, u)
	}
	return out, rows.Err()
}

func (s *Store) CreateUser(u User) (User, error) {
	if u.ID == "" {
		u.ID = NewID("usr")
	}
	h := sha256.Sum256([]byte(u.Password))
	_, err := s.db.Exec(`INSERT INTO users(id,username,role,password_hash) VALUES(?,?,?,?)`,
		u.ID, u.Username, u.Role, hex.EncodeToString(h[:]))
	u.Password = ""
	return u, err
}

func (s *Store) DeleteUser(id string) error {
	_, err := s.db.Exec(`DELETE FROM users WHERE id=?`, id)
	return err
}

func (a *API) listUsers(w http.ResponseWriter, _ *http.Request) {
	list, err := a.store.ListUsers()
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"users": list})
}

func (a *API) createUser(w http.ResponseWriter, r *http.Request) {
	var u User
	if err := json.NewDecoder(r.Body).Decode(&u); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	out, err := a.store.CreateUser(u)
	if err != nil {
		writeErr(w, 400, "E_USER", err.Error())
		return
	}
	writeJSON(w, 201, out)
}

func (a *API) deleteUser(w http.ResponseWriter, r *http.Request) {
	if err := a.store.DeleteUser(r.PathValue("id")); err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	writeJSON(w, 200, map[string]bool{"ok": true})
}
