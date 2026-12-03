package server

import (
	"encoding/json"
	"errors"
	"net/http"
	"strings"
)

var errBadProject = errors.New("project name required")

type ProjectExport struct {
	Schema    string         `json:"schema"`
	Project   Project        `json:"project"`
	Pous      []Pou          `json:"pous"`
	Variables []Variable     `json:"variables"`
	Devices   []Device       `json:"devices"`
	Points    []DevicePoint  `json:"devicePoints"`
	Modules   []DeviceModule `json:"modules,omitempty"`
	Forces    []ForceRecord  `json:"forces,omitempty"`
	Tasks     []Task         `json:"tasks,omitempty"`
	Tags      []GlobalTag    `json:"tags,omitempty"`
}

type ForceRecord struct {
	DeviceID string  `json:"deviceId"`
	PointID  string  `json:"pointId"`
	Value    float64 `json:"value"`
}

func (a *API) exportProject(w http.ResponseWriter, r *http.Request) {
	exp, err := a.buildExport(r.PathValue("id"))
	if err != nil {
		writeErr(w, 404, "E_NOT_FOUND", "project not found")
		return
	}
	writeJSON(w, 200, exp)
}

func (a *API) importProject(w http.ResponseWriter, r *http.Request) {
	var in ProjectExport
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_JSON", "invalid json")
		return
	}
	p, err := a.importProjectData(in)
	if err != nil {
		writeErr(w, 400, "E_IMPORT", err.Error())
		return
	}
	writeJSON(w, 201, p)
}

func (a *API) importProjectData(in ProjectExport) (Project, error) {
	if in.Project.Name == "" {
		return Project{}, errBadProject
	}
	p, err := a.store.CreateProject(Project{Name: in.Project.Name})
	if err != nil {
		return Project{}, err
	}
	return a.importInto(p, in, false)
}

func (a *API) importInto(p Project, in ProjectExport, preserveIDs bool) (Project, error) {
	_, _ = a.store.db.Exec(`DELETE FROM device_modules WHERE device_id IN (SELECT id FROM devices WHERE project_id=?)`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM device_points WHERE device_id IN (SELECT id FROM devices WHERE project_id=?)`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM devices WHERE project_id=?`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM variables WHERE project_id=?`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM tasks WHERE project_id=?`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM global_tags WHERE project_id=?`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM pous WHERE project_id=?`, p.ID)

	idMap := map[string]string{}
	for _, pou := range in.Pous {
		created, err := a.store.CreatePou(Pou{ProjectID: p.ID, Name: pou.Name, Kind: pou.Kind, Language: pou.Language, Body: pou.Body})
		if err != nil {
			return p, err
		}
		idMap[pou.ID] = created.ID
	}
	devMap := map[string]string{}
	pointMap := map[string]string{}
	_, _ = a.store.db.Exec(`DELETE FROM forces WHERE device_id IN (SELECT id FROM devices WHERE project_id=?)`, p.ID)
	for _, d := range in.Devices {
		nd := Device{ID: d.ID, ProjectID: p.ID, Name: d.Name, Type: d.Type, Protocol: d.Protocol, Address: d.Address, Params: d.Params, ByteOrder: d.ByteOrder, WordOrder: d.WordOrder}
		if !preserveIDs {
			nd.ID = ""
		}
		created, err := a.store.CreateDevice(nd)
		if err != nil {
			return p, err
		}
		devMap[d.ID] = created.ID
	}
	moduleMap := map[string]string{}
	for _, m := range in.Modules {
		nd := devMap[m.DeviceID]
		if nd == "" {
			continue
		}
		oldID := m.ID
		m.ID = ""
		m.DeviceID = nd
		created, err := a.store.CreateModule(m)
		if err != nil {
			return p, err
		}
		moduleMap[oldID] = created.ID
	}
	for _, pt := range in.Points {
		nd := devMap[pt.DeviceID]
		if nd == "" {
			continue
		}
		if preserveIDs {
			pt.ID = pt.ID
		} else {
			pt.ID = ""
		}
		pt.DeviceID = nd
		if pt.ModuleID != "" {
			pt.ModuleID = moduleMap[pt.ModuleID]
		}
		created, err := a.store.CreatePoint(pt)
		if err != nil {
			return p, err
		}
		pointMap[pt.ID] = created.ID
	}
	grouped := map[string][]Variable{}
	for _, v := range in.Variables {
		nid := idMap[v.PouID]
		if nid == "" && len(idMap) == 1 {
			for _, x := range idMap {
				nid = x
			}
		}
		if nid == "" {
			continue
		}
		if strings.HasPrefix(v.Binding, "dev:") {
			parts := strings.Split(v.Binding, ":")
			if len(parts) == 3 {
				d := devMap[parts[1]]
				pt := pointMap[parts[2]]
				if d != "" && pt != "" {
					v.Binding = "dev:" + d + ":" + pt
				}
			}
		}
		v.ID = ""
		v.ProjectID = p.ID
		v.PouID = nid
		grouped[nid] = append(grouped[nid], v)
	}
	for pouID, vs := range grouped {
		if _, _, err := a.store.UpdateVariables(pouID, vs); err != nil {
			return p, err
		}
	}
	for _, t := range in.Tags {
		t.ID = ""
		t.ProjectID = p.ID
		if strings.HasPrefix(t.Binding, "dev:") {
			parts := strings.Split(t.Binding, ":")
			if len(parts) == 3 {
				d, pt := devMap[parts[1]], pointMap[parts[2]]
				if d != "" && pt != "" {
					t.Binding = "dev:" + d + ":" + pt
				}
			}
		}
		_, _ = a.store.CreateTag(t)
	}
	for _, t := range in.Tasks {
		t.ID = ""
		t.ProjectID = p.ID
		if pid := idMap[t.ProgramID]; pid != "" {
			t.ProgramID = pid
		}
		_, _ = a.store.CreateTask(t)
	}
	for _, f := range in.Forces {
		nd := devMap[f.DeviceID]
		if nd == "" {
			continue
		}
		npt := pointMap[f.PointID]
		if npt == "" {
			continue
		}
		_, _ = a.store.db.Exec(`INSERT INTO forces(device_id,point_id,value) VALUES(?,?,?) ON CONFLICT(device_id,point_id) DO UPDATE SET value=excluded.value`, nd, npt, f.Value)
	}
	return p, nil
}
