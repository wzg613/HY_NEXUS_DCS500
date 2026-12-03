package server

import (
	"encoding/base64"
	"encoding/json"
	"fmt"
	"hash/crc32"
	"io"
	"net/http"
	"os"
	"strings"

	"nexus-dcs/compiler"
)

func compilerCompile(sources []string) ([]compiler.Result, compiler.Diagnostics) {
	return compiler.CompileUnit(sources)
}

func nscEmit(r compiler.Result) ([]byte, error) {
	return (compiler.NSCBackend{}).Emit(r.IR)
}

func ctrlURL() string {
	if v := os.Getenv("NEXUS_CTRL_URL"); v != "" {
		return v
	}
	return "http://127.0.0.1:8099"
}
func modbusAddr() string {
	if v := os.Getenv("NEXUS_CTRL_MODBUS"); v != "" {
		return v
	}
	return "127.0.0.1:1502"
}

func ctrlPost(path string, body []byte) ([]byte, int, error) {
	req, err := http.NewRequest(http.MethodPost, ctrlURL()+path, strings.NewReader(string(body)))
	if err != nil {
		return nil, 0, err
	}
	req.Header.Set("Content-Type", "application/json")
	if tok := os.Getenv("NEXUS_CTRL_TOKEN"); tok != "" {
		req.Header.Set("X-Nexus-Token", tok)
	}
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return nil, 0, err
	}
	return readAll(resp), resp.StatusCode, nil
}

// DownloadProject 编译项目并把 .nsc + 绑定下发控制器。
func (a *API) downloadProject(w http.ResponseWriter, r *http.Request) {
	pous, err := a.store.ListPous(r.PathValue("id"))
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	if len(pous) == 0 {
		writeErr(w, 400, "E_PROJECT", "no POUs")
		return
	}
	if err := a.store.ValidateLibraries(r.PathValue("id")); err != nil {
		writeErr(w, 400, "E_LIB", err.Error())
		return
	}
	var reqBody struct {
		PouName string `json:"pouName"`
	}
	_ = json.NewDecoder(r.Body).Decode(&reqBody)
	srcs := []compiler.Source{}
	for _, lib := range a.store.orderedLibraries(r.PathValue("id")) {
		if strings.TrimSpace(lib.Content) == "" {
			continue
		}
		srcs = append(srcs, compiler.Source{Namespace: lib.Name, Body: lib.Content, Visible: lib.Visibility != "PRIVATE"})
	}
	for _, p := range pous {
		srcs = append(srcs, compiler.Source{Body: p.Body})
	}
	results, diags := compiler.CompileProjectWithModel(srcs, a.globalVars(r.PathValue("id")), a.instanceDecls(r.PathValue("id")))
	if diags.HasErrors() {
		writeJSON(w, 400, map[string]any{"ok": false, "results": results})
		return
	}
	var pkg []byte
	var pkgPou string
	targetBody := ""
	for _, res := range results {
		if res.Pou == nil || res.Pou.Kind != "PROGRAM" {
			continue
		}
		if reqBody.PouName != "" && res.Pou.Name != reqBody.PouName {
			continue
		}
		b, err := nscEmit(res)
		if err != nil {
			writeErr(w, 400, "E_COMPILE", err.Error())
			return
		}
		pkg = b
		pkgPou = res.Pou.Name
		break
	}
	if pkg == nil {
		writeErr(w, 400, "E_COMPILE", "no PROGRAM to download")
		return
	}
	for _, p := range pous {
		if p.Name == pkgPou {
			targetBody = p.Body
			break
		}
	}
	vars := []Variable{}
	for _, p := range pous {
		list, err := a.store.ListVariables(p.ID)
		if err == nil {
			vars = append(vars, list...)
		}
	}
	var ins, outs []string
	for _, v := range vars {
		switch v.Scope {
		case "VAR_INPUT":
			ins = append(ins, v.Binding)
		case "VAR_OUTPUT":
			outs = append(outs, v.Binding)
		}
	}
	if r.URL.Query().Get("preview") == "1" {
		active := any(nil)
		if raw, _, err := ctrlGet("/ctrl/program/state"); err == nil {
			var st map[string]any
			if json.Unmarshal(raw, &st) == nil {
				active = st
			}
		}
		crc := uint32(0)
		if len(pkg) > 28 {
			crc = crc32.ChecksumIEEE(pkg[28 : 28+int(binaryLE32(pkg[20:24]))])
		}
		diff := []DiffLine{}
		baselineAt := ""
		if base, ok := a.store.GetBaseline(r.PathValue("id"), pkgPou); ok {
			diff = diffLines(base.Body, targetBody)
			baselineAt = base.UpdatedAt
		}
		writeJSON(w, 200, map[string]any{
			"ok": true, "pou": pkgPou, "inputs": len(ins), "outputs": len(outs),
			"packageBytes": len(pkg), "crc": crc, "controller": active,
			"diff": diff, "baselineAt": baselineAt,
		})
		return
	}
	if status, body := loadBindActivate(pkg, ins, outs); status != 200 {
		a.store.LogEvent(r.PathValue("id"), "download", "error", "download failed: "+string(body))
		writeErr(w, status, "E_CTRL", string(body))
		return
	}
	var ctrl struct {
		ID int `json:"id"`
	}
	_ = ctrl
	crc := uint32(0)
	if len(pkg) > 28 {
		crc = crc32.ChecksumIEEE(pkg[28 : 28+int(binaryLE32(pkg[20:24]))])
	}
	_ = a.store.SaveBaseline(r.PathValue("id"), pkgPou, targetBody, crc)
	a.store.LogEvent(r.PathValue("id"), "download", "info", "download activated pou="+pkgPou)
	writeJSON(w, 200, map[string]any{
		"ok": true, "pou": pkgPou, "inputs": len(ins), "outputs": len(outs),
		"package": base64.StdEncoding.EncodeToString(pkg),
	})
}

func loadBindActivate(pkg []byte, ins, outs []string) (int, []byte) {
	// load 需要原始字节，单独构造请求
	req, err := http.NewRequest(http.MethodPost, ctrlURL()+"/ctrl/program/load", strings.NewReader(string(pkg)))
	if err != nil {
		return 502, []byte(err.Error())
	}
	req.Header.Set("Content-Type", "application/octet-stream")
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return 502, []byte(err.Error())
	}
	body := readAll(resp)
	if resp.StatusCode != 200 {
		return resp.StatusCode, body
	}
	var loaded struct {
		ID int `json:"id"`
	}
	_ = json.Unmarshal(body, &loaded)
	bind, _ := json.Marshal(map[string]any{"id": loaded.ID, "inputs": ins, "outputs": outs})
	if b, st, err := ctrlPost("/ctrl/program/bindings", bind); err != nil || st != 200 {
		return 409, append([]byte("bindings: "), b...)
	}
	act, _ := json.Marshal(map[string]any{"id": loaded.ID})
	if b, st, err := ctrlPost("/ctrl/program/activate", act); err != nil || st != 200 {
		return 409, append([]byte("activate: "), b...)
	}
	return 200, []byte(fmt.Sprintf(`{"controllerId":%d}`, loaded.ID))
}

func readAll(resp *http.Response) []byte {
	defer resp.Body.Close()
	buf := make([]byte, 0, 1024)
	tmp := make([]byte, 1024)
	for {
		n, err := resp.Body.Read(tmp)
		buf = append(buf, tmp[:n]...)
		if err != nil {
			break
		}
	}
	return buf
}

func ctrlGet(path string) ([]byte, int, error) {
	req, err := http.NewRequest(http.MethodGet, ctrlURL()+path, nil)
	if err != nil {
		return nil, 0, err
	}
	if tok := os.Getenv("NEXUS_CTRL_TOKEN"); tok != "" {
		req.Header.Set("X-Nexus-Token", tok)
	}
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return nil, 0, err
	}
	return readAll(resp), resp.StatusCode, nil
}

func (a *API) controllerVars(w http.ResponseWriter, r *http.Request) {
	if r.Method == http.MethodGet {
		body, status, err := ctrlGet("/ctrl/program/vars")
		if err != nil {
			writeErr(w, 502, "E_CTRL", err.Error())
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(status)
		_, _ = w.Write(body)
		return
	}
	var body []byte
	if r.Body != nil {
		body, _ = readAllBody(r)
	}
	rb, status, err := ctrlPost("/ctrl/program/vars", body)
	if err != nil {
		writeErr(w, 502, "E_CTRL", err.Error())
		return
	}
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_, _ = w.Write(rb)
}

func readAllBody(r *http.Request) ([]byte, error) { return io.ReadAll(r.Body) }

func (a *API) controllerDebug(w http.ResponseWriter, r *http.Request) {
	if r.Method == http.MethodGet {
		body, status, err := ctrlGet("/ctrl/program/debug")
		if err != nil {
			writeErr(w, 502, "E_CTRL", err.Error())
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(status)
		_, _ = w.Write(body)
		return
	}
	var body []byte
	if r.Body != nil {
		body, _ = readAllBody(r)
	}
	rb, status, err := ctrlPost("/ctrl/program/debug", body)
	if err != nil {
		writeErr(w, 502, "E_CTRL", err.Error())
		return
	}
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_, _ = w.Write(rb)
}

func binaryLE32(b []byte) uint32 {
	if len(b) < 4 {
		return 0
	}
	return uint32(b[0]) | uint32(b[1])<<8 | uint32(b[2])<<16 | uint32(b[3])<<24
}

func ctrlPut(path string, body []byte) ([]byte, int, error) {
	req, err := http.NewRequest(http.MethodPut, ctrlURL()+path, strings.NewReader(string(body)))
	if err != nil {
		return nil, 0, err
	}
	req.Header.Set("Content-Type", "application/json")
	if tok := os.Getenv("NEXUS_CTRL_TOKEN"); tok != "" {
		req.Header.Set("X-Nexus-Token", tok)
	}
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		return nil, 0, err
	}
	return readAll(resp), resp.StatusCode, nil
}

func (a *API) downloadTask(w http.ResponseWriter, r *http.Request) {
	projectID := r.PathValue("id")
	taskID := r.PathValue("taskId")
	task, err := a.store.GetTask(taskID)
	if err != nil || task.ProjectID != projectID {
		writeErr(w, 404, "E_TASK", "task not found")
		return
	}
	if task.ProgramID == "" {
		writeErr(w, 400, "E_TASK", "task has no program")
		return
	}
	pous, err := a.store.ListPous(projectID)
	if err != nil {
		writeErr(w, 500, "E_DB", err.Error())
		return
	}
	var target *Pou
	for i := range pous {
		if pous[i].ID == task.ProgramID {
			target = &pous[i]
			break
		}
	}
	if target == nil || target.Kind != "PROGRAM" {
		writeErr(w, 400, "E_TASK", "program not found")
		return
	}
	srcs := []compiler.Source{}
	for _, lib := range a.store.orderedLibraries(projectID) {
		if strings.TrimSpace(lib.Content) == "" {
			continue
		}
		srcs = append(srcs, compiler.Source{Namespace: lib.Name, Body: lib.Content, Visible: lib.Visibility != "PRIVATE"})
	}
	for _, p := range pous {
		srcs = append(srcs, compiler.Source{Body: p.Body})
	}
	results, diags := compiler.CompileProjectWithModel(srcs, a.globalVars(projectID), a.instanceDecls(projectID))
	if diags.HasErrors() {
		writeErr(w, 400, "E_COMPILE", "compile failed")
		return
	}
	var pkg []byte
	var lines []int
	for _, res := range results {
		if res.Pou != nil && res.Pou.Kind == "PROGRAM" && res.Pou.Name == target.Name {
			pkg, err = nscEmit(res)
			if err != nil {
				writeErr(w, 400, "E_NSC", err.Error())
				return
			}
			if res.IR != nil {
				lines = make([]int, len(res.IR.Instrs))
				for i, ins := range res.IR.Instrs {
					lines[i] = ins.Line
				}
			}
			break
		}
	}
	if len(pkg) == 0 {
		writeErr(w, 400, "E_NSC", "no package")
		return
	}
	req, _ := http.NewRequest(http.MethodPost, ctrlURL()+"/ctrl/tasks/"+taskID+"/load", strings.NewReader(string(pkg)))
	req.Header.Set("Content-Type", "application/octet-stream")
	if tok := os.Getenv("NEXUS_CTRL_TOKEN"); tok != "" {
		req.Header.Set("X-Nexus-Token", tok)
	}
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		writeErr(w, 502, "E_CTRL", err.Error())
		return
	}
	body, status := readAll(resp), resp.StatusCode
	if status != 200 {
		writeErr(w, resp.StatusCode, "E_CTRL", string(body))
		return
	}
	vars, _ := a.store.ListVariables(target.ID)
	var ins, outs []string
	for _, v := range vars {
		if v.Scope == "VAR_INPUT" {
			ins = append(ins, v.Binding)
		}
		if v.Scope == "VAR_OUTPUT" {
			outs = append(outs, v.Binding)
		}
	}
	bindBody, _ := json.Marshal(map[string]any{"inputs": ins, "outputs": outs})
	if b, status, err := ctrlPost("/ctrl/tasks/"+taskID+"/bindings", bindBody); err != nil || status != 200 {
		writeErr(w, 400, "E_BINDING", string(b))
		return
	}
	cfg, _ := json.Marshal(map[string]any{"name": task.Name, "periodMs": task.IntervalMs,
		"priority": task.Priority, "watchdogMs": task.IntervalMs * 2, "enabled": task.Enabled})
	if b, status, err := ctrlPut("/ctrl/tasks/"+taskID, cfg); err != nil || status != 200 {
		a.store.LogEvent(projectID, "task-download", "error", "config failed: "+string(b))
		writeErr(w, 400, "E_TASK", string(b))
		return
	}
	a.store.LogEvent(projectID, "task-download", "info", "task="+taskID+" pou="+target.Name)
	writeJSON(w, 200, map[string]any{"ok": true, "task": taskID, "pou": target.Name, "inputs": len(ins), "outputs": len(outs), "lines": lines})
}

func (a *API) controllerTasksProxy(w http.ResponseWriter, r *http.Request) {
	path := "/ctrl/tasks" + strings.TrimPrefix(r.URL.Path, "/api/v1/ctrl/tasks")
	var body []byte
	if r.Body != nil {
		body, _ = readAllBody(r)
	}
	var rb []byte
	var status int
	var err error
	switch r.Method {
	case http.MethodGet:
		rb, status, err = ctrlGet(path)
	case http.MethodPut:
		rb, status, err = ctrlPut(path, body)
	case http.MethodPost:
		rb, status, err = ctrlPost(path, body)
	case http.MethodDelete:
		req, e := http.NewRequest(http.MethodDelete, ctrlURL()+path, nil)
		if e != nil {
			err = e
			break
		}
		resp, e := http.DefaultClient.Do(req)
		if e != nil {
			err = e
			break
		}
		rb, status = readAll(resp), resp.StatusCode
	default:
		writeErr(w, 405, "E_METHOD", "method not allowed")
		return
	}
	if err != nil {
		writeErr(w, 502, "E_CTRL", err.Error())
		return
	}
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_, _ = w.Write(rb)
}

func (a *API) rollbackProject(w http.ResponseWriter, r *http.Request) {
	body, status, err := ctrlPost("/ctrl/program/rollback", []byte("{}"))
	if err != nil {
		writeErr(w, 502, "E_CTRL", err.Error())
		return
	}
	if status != 200 {
		a.store.LogEvent(r.PathValue("id"), "rollback", "error", "rollback failed: "+string(body))
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(status)
		_, _ = w.Write(body)
		return
	}
	a.store.LogEvent(r.PathValue("id"), "rollback", "info", "rollback ok")
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_, _ = w.Write(body)
}
