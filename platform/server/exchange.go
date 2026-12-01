package server

import (
	"encoding/json"
	"errors"
	"net/http"
)

var errBadProject = errors.New("project name required")

type ProjectExport struct {
	Schema    string        `json:"schema"`
	Project   Project       `json:"project"`
	Pous      []Pou         `json:"pous"`
	Variables []Variable    `json:"variables"`
	Devices   []Device      `json:"devices"`
	Points    []DevicePoint `json:"devicePoints"`
	Forces    []ForceRecord `json:"forces,omitempty"`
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
	return a.importInto(p, in)
}

func (a *API) importInto(p Project, in ProjectExport) (Project, error) {
	// 清空现有内容（原地恢复）
	_, _ = a.store.db.Exec(`DELETE FROM device_points WHERE device_id IN (SELECT id FROM devices WHERE project_id=?)`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM devices WHERE project_id=?`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM variables WHERE project_id=?`, p.ID)
	_, _ = a.store.db.Exec(`DELETE FROM pous WHERE project_id=?`, p.ID)

	idMap := map[string]string{}
	for _, pou := range in.Pous {
		created, err := a.store.CreatePou(Pou{ProjectID: p.ID, Name: pou.Name, Kind: pou.Kind, Language: pou.Language, Body: pou.Body})
		if err != nil {
			return p, err
		}
		idMap[pou.ID] = created.ID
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
	_, _ = a.store.db.Exec(`DELETE FROM forces WHERE device_id IN (SELECT id FROM devices WHERE project_id=?)`, p.ID)
	devMap := map[string]string{}
	for _, d := range in.Devices {
		nd, err := a.store.CreateDevice(Device{ProjectID: p.ID, Name: d.Name, Type: d.Type, Protocol: d.Protocol, Address: d.Address, Params: d.Params, ByteOrder: d.ByteOrder, WordOrder: d.WordOrder})
		if err != nil {
			return p, err
		}
		devMap[d.ID] = nd.ID
	}
	for _, pt := range in.Points {
		nd := devMap[pt.DeviceID]
		if nd == "" {
			continue
		}
		pt.ID = ""
		pt.DeviceID = nd
		if _, err := a.store.CreatePoint(pt); err != nil {
			return p, err
		}
	}
	return p, nil
}
