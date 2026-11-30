package main

import (
	"encoding/base64"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
)

type compileResult struct {
	OK           bool   `json:"ok"`
	Instructions int    `json:"instructions"`
	Inputs       int    `json:"inputs"`
	Outputs      int    `json:"outputs"`
	Locals       int    `json:"locals"`
	Package      string `json:"package"`
}

func compileST(w http.ResponseWriter, r *http.Request) {
	var in struct {
		Source string `json:"source"`
	}
	if err := json.NewDecoder(r.Body).Decode(&in); err != nil {
		writeErr(w, 400, "E_ST", "invalid json")
		return
	}
	res, err := compileSource(in.Source)
	if err != nil {
		writeErr(w, 400, "E_ST", err.Error())
		return
	}
	writeJSON(w, 200, res)
}

func compileFBD(w http.ResponseWriter, r *http.Request) {
	data, err := io.ReadAll(io.LimitReader(r.Body, 2<<20))
	if err != nil {
		writeErr(w, 400, "E_FBD", "read body")
		return
	}
	st, warns, err := FbdToST(data)
	if err != nil {
		writeErr(w, 400, "E_FBD", err.Error())
		return
	}
	if _, err := compileSource(st); err != nil {
		writeErr(w, 400, "E_FBD", err.Error())
		return
	}
	writeJSON(w, 200, map[string]any{"st": st, "warnings": warns})
}

func compileSource(src string) (compileResult, error) {
	dir, err := os.MkdirTemp("", "nexus-stc-*")
	if err != nil {
		return compileResult{}, err
	}
	defer os.RemoveAll(dir)
	stPath := filepath.Join(dir, "in.st")
	pkgPath := filepath.Join(dir, "out.nsc")
	if err := os.WriteFile(stPath, []byte(src), 0o600); err != nil {
		return compileResult{}, err
	}
	cmd := exec.Command(stcPath, stPath, "--json", "--package", pkgPath)
	out, err := cmd.Output()
	if err != nil {
		var ee *exec.ExitError
		if errors.As(err, &ee) && len(out) > 0 {
			var res struct {
				OK    bool   `json:"ok"`
				Error string `json:"error"`
			}
			if json.Unmarshal(out, &res) == nil && res.Error != "" {
				return compileResult{}, errors.New(res.Error)
			}
		}
		return compileResult{}, errors.New("nexus-stc: " + err.Error())
	}
	var res struct {
		OK           bool   `json:"ok"`
		Instructions int    `json:"instructions"`
		Inputs       int    `json:"inputs"`
		Outputs      int    `json:"outputs"`
		Locals       int    `json:"locals"`
		Error        string `json:"error"`
	}
	if err := json.Unmarshal(out, &res); err != nil {
		return compileResult{}, errors.New("nexus-stc output: " + string(out))
	}
	if !res.OK {
		return compileResult{}, errors.New(res.Error)
	}
	pkg, err := os.ReadFile(pkgPath)
	if err != nil {
		return compileResult{}, err
	}
	return compileResult{
		OK: true, Instructions: res.Instructions, Inputs: res.Inputs,
		Outputs: res.Outputs, Locals: res.Locals,
		Package: base64.StdEncoding.EncodeToString(pkg),
	}, nil
}

var _ = strings.TrimSpace
