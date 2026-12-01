package server

func (s *Store) ListForces() (map[string]map[string]float64, error) {
	rows, err := s.db.Query(`SELECT device_id,point_id,value FROM forces`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	out := map[string]map[string]float64{}
	for rows.Next() {
		var d, p string
		var v float64
		if err := rows.Scan(&d, &p, &v); err != nil {
			return nil, err
		}
		if out[d] == nil {
			out[d] = map[string]float64{}
		}
		out[d][p] = v
	}
	return out, rows.Err()
}

func (s *Store) SetForce(deviceID, pointID string, value float64) error {
	_, err := s.db.Exec(`INSERT INTO forces(device_id,point_id,value) VALUES(?,?,?) ON CONFLICT(device_id,point_id) DO UPDATE SET value=excluded.value`,
		deviceID, pointID, value)
	return err
}

func (s *Store) ClearForce(deviceID, pointID string) error {
	_, err := s.db.Exec(`DELETE FROM forces WHERE device_id=? AND point_id=?`, deviceID, pointID)
	return err
}

func (s *Store) projectForces(projectID string) []ForceRecord {
	rows, err := s.db.Query(`SELECT f.device_id,f.point_id,f.value FROM forces f JOIN devices d ON d.id=f.device_id WHERE d.project_id=?`, projectID)
	if err != nil {
		return nil
	}
	defer rows.Close()
	out := []ForceRecord{}
	for rows.Next() {
		var f ForceRecord
		if rows.Scan(&f.DeviceID, &f.PointID, &f.Value) == nil {
			out = append(out, f)
		}
	}
	return out
}
