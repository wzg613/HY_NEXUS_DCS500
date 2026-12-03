package server

import (
	"crypto/sha256"
	"encoding/hex"
	"fmt"
	"regexp"
	"strings"

	"nexus-dcs/compiler"
)

func (a *API) pouSignature(p Pou) string {
	h := sha256.New()
	fmt.Fprintf(h, "%s|%s|%s|%s|%s", p.ID, p.Name, p.Kind, p.InstanceOf, p.Body)
	return hex.EncodeToString(h.Sum(nil))
}

func (a *API) globalSignature(projectID string) string {
	h := sha256.New()
	for _, t := range func() []GlobalTag { x, _ := a.store.ListTags(projectID); return x }() {
		fmt.Fprintf(h, "T|%s|%s|%s|%s|%t\n", t.Name, t.Type, t.Address, t.Binding, t.Retain)
	}
	for _, l := range a.store.orderedLibraries(projectID) {
		fmt.Fprintf(h, "L|%s|%s|%s|%s\n", l.Name, l.Version, l.Visibility, l.Content)
	}
	return hex.EncodeToString(h.Sum(nil))
}

// compileProjectIncremental 只重编变更 POU 及其调用者，其余复用缓存结果。
func (a *API) compileProjectIncremental(projectID string) (map[string]any, int, string, string) {
	pous, err := a.store.ListPous(projectID)
	if err != nil {
		return nil, 500, "E_DB", err.Error()
	}
	if len(pous) == 0 {
		return nil, 400, "E_PROJECT", "no POUs"
	}
	sigs := map[string]string{}
	for _, p := range pous {
		sigs[p.ID] = a.pouSignature(p)
	}
	gsig := a.globalSignature(projectID)

	a.compileMu.Lock()
	prevSigs := a.pouSig[projectID]
	prevCache := a.pouCache[projectID]
	prevGlobal := a.pouGlobalSig[projectID]
	a.compileMu.Unlock()

	full := func() (map[string]any, int, string, string) {
		payload, st, code, msg := a.compileProjectPayload(projectID)
		if payload == nil {
			return payload, st, code, msg
		}
		payload["_selected"] = len(pous)
		if arr, ok := payload["results"].([]pouResultDTO); ok {
			cache := map[string]pouResultDTO{}
			for i, p := range pous {
				if i < len(arr) {
					cache[p.ID] = arr[i]
				}
			}
			a.compileMu.Lock()
			a.pouCache[projectID] = cache
			a.pouSig[projectID] = sigs
			a.pouGlobalSig[projectID] = gsig
			a.compileMu.Unlock()
		}
		return payload, st, code, msg
	}

	if prevCache == nil || prevSigs == nil || prevGlobal != gsig {
		return full()
	}

	selected := map[string]bool{}
	changedNames := []string{}
	for _, p := range pous {
		if prevSigs[p.ID] != sigs[p.ID] {
			selected[p.Name] = true
			selected[strings.ToUpper(p.Name)] = true
			changedNames = append(changedNames, p.Name)
		}
	}
	if len(changedNames) == 0 {
		// 无 POU 变化：直接使用缓存结果
		out := make([]pouResultDTO, 0, len(pous))
		for _, p := range pous {
			out = append(out, prevCache[p.ID])
		}
		return map[string]any{"ok": !hasDiagErrors(out), "results": out, "_selected": 0}, 200, "", ""
	}
	// 调用者闭包：任何 POU 正文引用变更名称则需重编
	for {
		added := false
		for _, p := range pous {
			if selected[p.Name] {
				continue
			}
			for _, name := range changedNames {
				re := regexp.MustCompile(`(?i)\b` + regexp.QuoteMeta(name) + `\b`)
				if re.MatchString(p.Body) {
					selected[p.Name] = true
					selected[strings.ToUpper(p.Name)] = true
					changedNames = append(changedNames, p.Name)
					added = true
					break
				}
			}
		}
		if !added {
			break
		}
	}

	srcs := []compiler.Source{}
	for _, lib := range a.store.orderedLibraries(projectID) {
		if strings.TrimSpace(lib.Content) == "" {
			continue
		}
		srcs = append(srcs, compiler.Source{Namespace: lib.Name, Body: lib.Content, Visible: lib.Visibility != "PRIVATE"})
	}
	for _, p := range pous {
		if p.Kind == "INSTANCE_DB" {
			continue
		}
		src, err := pouSource(p)
		if err != nil {
			return nil, 400, "E_FBD", err.Error()
		}
		srcs = append(srcs, compiler.Source{Body: src})
	}
	results, _ := compiler.CompileProjectSelected(srcs, a.globalVars(projectID), a.instanceDecls(projectID), selected)
	byUpper := map[string]pouResultDTO{}
	for _, r := range results {
		byUpper[strings.ToUpper(r.Pou.Name)] = toDTO(r)
	}

	merged := make([]pouResultDTO, 0, len(pous))
	cache := map[string]pouResultDTO{}
	for _, p := range pous {
		var dto pouResultDTO
		if selected[p.Name] {
			found, ok := byUpper[strings.ToUpper(p.Name)]
			if !ok {
				return full()
			}
			dto = found
		} else {
			dto = prevCache[p.ID]
		}
		merged = append(merged, dto)
		cache[p.ID] = dto
	}
	a.compileMu.Lock()
	a.pouCache[projectID] = cache
	a.pouSig[projectID] = sigs
	a.pouGlobalSig[projectID] = gsig
	a.compileMu.Unlock()
	return map[string]any{"ok": !hasDiagErrors(merged), "results": merged, "_selected": len(selected)}, 200, "", ""
}

func hasDiagErrors(results []pouResultDTO) bool {
	for _, r := range results {
		for _, d := range r.Diagnostics {
			if d.Severity == 0 {
				return true
			}
		}
	}
	return false
}
