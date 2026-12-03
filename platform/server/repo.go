package server

import (
	"database/sql"
	"errors"
	"time"

	_ "modernc.org/sqlite"
)

type Store struct{ db *sql.DB }

func Open(path string) (*Store, error) {
	db, err := sql.Open("sqlite", path)
	if err != nil {
		return nil, err
	}
	s := &Store{db: db}
	if err := s.migrate(); err != nil {
		db.Close()
		return nil, err
	}
	return s, nil
}

func (s *Store) Close() error { return s.db.Close() }

func (s *Store) migrate() error {
	_, err := s.db.Exec(`CREATE TABLE IF NOT EXISTS schema_version (version INTEGER NOT NULL)`)
	if err != nil {
		return err
	}
	if _, err := s.db.Exec(schemaSQL); err != nil {
		return err
	}
	_, _ = s.db.Exec(`ALTER TABLE variables ADD COLUMN binding TEXT NOT NULL DEFAULT ''`)
	_, _ = s.db.Exec(`ALTER TABLE devices ADD COLUMN name TEXT NOT NULL DEFAULT ''`)
	_, _ = s.db.Exec(`ALTER TABLE device_points ADD COLUMN byte_order TEXT NOT NULL DEFAULT 'AB'`)
	_, _ = s.db.Exec(`ALTER TABLE device_points ADD COLUMN word_order TEXT NOT NULL DEFAULT 'AB'`)
	_, _ = s.db.Exec(`ALTER TABLE variables ADD COLUMN target TEXT NOT NULL DEFAULT ''`)
	_, _ = s.db.Exec(`ALTER TABLE devices ADD COLUMN byte_order TEXT NOT NULL DEFAULT 'AB'`)
	_, _ = s.db.Exec(`ALTER TABLE devices ADD COLUMN word_order TEXT NOT NULL DEFAULT 'AB'`)
	_, _ = s.db.Exec(`ALTER TABLE libraries ADD COLUMN visibility TEXT NOT NULL DEFAULT 'PUBLIC'`)
	_, _ = s.db.Exec(`ALTER TABLE pous ADD COLUMN instance_of TEXT NOT NULL DEFAULT ''`)
	_, _ = s.db.Exec(`ALTER TABLE variables ADD COLUMN constant INTEGER NOT NULL DEFAULT 0`)
	_, _ = s.db.Exec(`ALTER TABLE device_points ADD COLUMN module_id TEXT NOT NULL DEFAULT ''`)
	var n int
	_ = s.db.QueryRow(`SELECT COUNT(*) FROM schema_version`).Scan(&n)
	if n == 0 {
		_, err = s.db.Exec(`INSERT INTO schema_version(version) VALUES(1)`)
	}
	return err
}

func (s *Store) CreateProject(p Project) (Project, error) {
	if p.ID == "" {
		p.ID = NewID("prj")
	}
	if p.Name == "" {
		return p, errors.New("name required")
	}
	if p.CreatedAt == "" {
		p.CreatedAt = time.Now().Format(time.RFC3339)
	}
	if p.SchemaVersion == 0 {
		p.SchemaVersion = 1
	}
	_, err := s.db.Exec(`INSERT INTO projects(id,name,schema_version,created_at,owner_id) VALUES(?,?,?,?,?)`,
		p.ID, p.Name, p.SchemaVersion, p.CreatedAt, p.OwnerID)
	return p, err
}

func (s *Store) GetProject(id string) (Project, error) {
	var p Project
	err := s.db.QueryRow(`SELECT id,name,schema_version,created_at,COALESCE(owner_id,'') FROM projects WHERE id=?`, id).
		Scan(&p.ID, &p.Name, &p.SchemaVersion, &p.CreatedAt, &p.OwnerID)
	return p, err
}

func (s *Store) ListProjects() ([]Project, error) {
	rows, err := s.db.Query(`SELECT id,name,schema_version,created_at,COALESCE(owner_id,'') FROM projects ORDER BY created_at`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Project{}
	for rows.Next() {
		var p Project
		if err := rows.Scan(&p.ID, &p.Name, &p.SchemaVersion, &p.CreatedAt, &p.OwnerID); err != nil {
			return nil, err
		}
		out = append(out, p)
	}
	return out, rows.Err()
}

func (s *Store) CreatePou(p Pou) (Pou, error) {
	if p.ID == "" {
		p.ID = NewID("pou")
	}
	if p.Language == "" {
		p.Language = "ST"
	}
	if p.InterfaceJSON == "" {
		p.InterfaceJSON = "{}"
	}
	_, err := s.db.Exec(`INSERT INTO pous(id,project_id,name,kind,language,interface_json,body,checksum,instance_of) VALUES(?,?,?,?,?,?,?,?,?)`,
		p.ID, p.ProjectID, p.Name, p.Kind, p.Language, p.InterfaceJSON, p.Body, p.Checksum, p.InstanceOf)
	if err == nil {
		err = s.syncDecls(p)
	}
	return p, err
}

func (s *Store) GetPou(id string) (Pou, error) {
	var p Pou
	err := s.db.QueryRow(`SELECT id,project_id,name,kind,language,interface_json,body,checksum,COALESCE(instance_of,'') FROM pous WHERE id=?`, id).
		Scan(&p.ID, &p.ProjectID, &p.Name, &p.Kind, &p.Language, &p.InterfaceJSON, &p.Body, &p.Checksum, &p.InstanceOf)
	return p, err
}

func (s *Store) UpdatePou(p Pou) (Pou, error) {
	_, err := s.db.Exec(`UPDATE pous SET name=?, kind=?, language=?, body=?, checksum=?, instance_of=? WHERE id=?`,
		p.Name, p.Kind, p.Language, p.Body, p.Checksum, p.InstanceOf, p.ID)
	if err == nil {
		err = s.syncDecls(p)
	}
	return p, err
}

func (s *Store) ListPous(projectID string) ([]Pou, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,kind,language,interface_json,body,checksum,COALESCE(instance_of,'') FROM pous WHERE project_id=? ORDER BY name`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Pou{}
	for rows.Next() {
		var p Pou
		if err := rows.Scan(&p.ID, &p.ProjectID, &p.Name, &p.Kind, &p.Language, &p.InterfaceJSON, &p.Body, &p.Checksum, &p.InstanceOf); err != nil {
			return nil, err
		}
		out = append(out, p)
	}
	return out, rows.Err()
}

func (s *Store) DeletePou(id string) error {
	if _, err := s.db.Exec(`DELETE FROM variables WHERE pou_id=?`, id); err != nil {
		return err
	}
	_, err := s.db.Exec(`DELETE FROM pous WHERE id=?`, id)
	return err
}
