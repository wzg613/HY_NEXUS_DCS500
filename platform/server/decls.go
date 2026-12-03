package server

import (
	"database/sql"

	"nexus-dcs/compiler"
)

// syncDecls 从 POU 源码解析 VAR 段，刷新 variables/symbols。
func (s *Store) syncDecls(p Pou) error {
	r := compiler.Compile(p.Body)
	var vars []compiler.VarDecl
	if r.Pou != nil {
		vars = r.Pou.Vars
	}
	tx, err := s.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	if _, err := tx.Exec(`DELETE FROM variables WHERE pou_id=?`, p.ID); err != nil {
		return err
	}
	if _, err := tx.Exec(`DELETE FROM symbols WHERE owner_id=?`, p.ID); err != nil {
		return err
	}
	if err := insertSymbol(tx, p.ProjectID, p.Name, "POU", string(r.Pou.Kind), p.ID); err != nil {
		return err
	}
	for _, v := range vars {
		if _, err := tx.Exec(`INSERT INTO variables(id,project_id,pou_id,name,type,scope,init,retain,constant,comment,binding,target) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)`,
			NewID("var"), p.ProjectID, p.ID, v.Name, v.Type, string(v.Scope), "", 0, 0, "", "", ""); err != nil {
			return err
		}
		if err := insertSymbol(tx, p.ProjectID, v.Name, "VAR", v.Type, p.ID); err != nil {
			return err
		}
	}
	return tx.Commit()
}

func insertSymbol(tx *sql.Tx, projectID, name, kind, typ, owner string) error {
	_, err := tx.Exec(`INSERT INTO symbols(id,project_id,name,kind,type,owner_id,ref_count) VALUES(?,?,?,?,?,?,0)`,
		NewID("sym"), projectID, name, kind, typ, owner)
	return err
}

func (s *Store) ListVariables(pouID string) ([]Variable, error) {
	rows, err := s.db.Query(`SELECT id,project_id,COALESCE(pou_id,''),name,type,scope,COALESCE(init,''),retain,COALESCE(comment,''),COALESCE(binding,''),COALESCE(target,''),constant FROM variables WHERE pou_id=? ORDER BY rowid`, pouID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Variable{}
	for rows.Next() {
		var v Variable
		var retain, cst int
		if err := rows.Scan(&v.ID, &v.ProjectID, &v.PouID, &v.Name, &v.Type, &v.Scope, &v.Init, &retain, &v.Comment, &v.Binding, &v.Target, &cst); err != nil {
			return nil, err
		}
		v.Retain = retain != 0
		v.Constant = cst != 0
		out = append(out, v)
	}
	return out, rows.Err()
}

type Symbol struct {
	ID        string `json:"id"`
	ProjectID string `json:"projectId"`
	Name      string `json:"name"`
	Kind      string `json:"kind"`
	Type      string `json:"type"`
	OwnerID   string `json:"ownerId"`
	RefCount  int    `json:"refCount"`
}

func (s *Store) ListSymbols(projectID string) ([]Symbol, error) {
	rows, err := s.db.Query(`SELECT id,project_id,name,kind,type,COALESCE(owner_id,''),ref_count FROM symbols WHERE project_id=? ORDER BY name`, projectID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := []Symbol{}
	for rows.Next() {
		var v Symbol
		if err := rows.Scan(&v.ID, &v.ProjectID, &v.Name, &v.Kind, &v.Type, &v.OwnerID, &v.RefCount); err != nil {
			return nil, err
		}
		out = append(out, v)
	}
	return out, rows.Err()
}
