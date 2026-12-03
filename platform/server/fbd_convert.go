package server

// FBD(version>=2 图) → ST 文本转换器（DCS 控制器路线）。
//
// 覆盖：
//   - 组合：位逻辑/比较/四则/MIN/MAX/RANGE
//   - 状态：TON/TOF/CTU/CTD/R_TRIG/F_TRIG/SR/RS（用 ST 内部变量 + NOW() 实现）
// 不支持：TP、转换、SEL/MUX、MOD/EXPT/ABS，以及反馈环；遇到即报错。

import (
	"encoding/json"
	"fmt"
	"regexp"
	"sort"
	"strconv"
	"strings"
)

type fbdVar struct {
	Name     string `json:"name"`
	Dir      string `json:"dir"`
	DataType string `json:"dataType"`
	TagID    int64  `json:"tagId"`
}

type fbdBlock struct {
	ID     string             `json:"id"`
	Type   string             `json:"type"`
	Params map[string]float64 `json:"params"`
}

type fbdWire struct {
	From string `json:"from"`
	To   string `json:"to"`
}

type fbdProgram struct {
	Version   int        `json:"version"`
	ID        string     `json:"id"`
	Name      string     `json:"name"`
	CycleMs   int        `json:"cycleMs"`
	Variables []fbdVar   `json:"variables"`
	Blocks    []fbdBlock `json:"blocks"`
	Wires     []fbdWire  `json:"wires"`
}

type fbdOp struct {
	inputs []string
	emit   func(a []string) string
}

type fbdStateSpec struct {
	ins    []string
	outs   []string
	params []string
}

var fbdStateful = map[string]fbdStateSpec{
	"TON":    {[]string{"IN"}, []string{"Q", "ET"}, []string{"PT"}},
	"TP":     {[]string{"IN"}, []string{"Q", "ET"}, []string{"PT"}},
	"TOF":    {[]string{"IN"}, []string{"Q", "ET"}, []string{"PT"}},
	"CTU":    {[]string{"CU", "R"}, []string{"Q", "CV"}, []string{"PV"}},
	"CTD":    {[]string{"CD", "LD"}, []string{"Q", "CV"}, []string{"PV"}},
	"R_TRIG": {[]string{"CLK"}, []string{"Q"}, nil},
	"F_TRIG": {[]string{"CLK"}, []string{"Q"}, nil},
	"SR":     {[]string{"S1", "R"}, []string{"Q1", "Q2"}, nil},
	"RS":     {[]string{"S", "R1"}, []string{"Q1", "Q2"}, nil},
}

var fbdOps = map[string]fbdOp{
	"AND": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " AND " + a[1] + ")" }},
	"OR":  {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " OR " + a[1] + ")" }},
	"XOR": {[]string{"IN1", "IN2"}, func(a []string) string {
		return "((" + a[0] + " AND NOT " + a[1] + ") OR (NOT " + a[0] + " AND " + a[1] + "))"
	}},
	"NAND": {[]string{"IN1", "IN2"}, func(a []string) string { return "NOT (" + a[0] + " AND " + a[1] + ")" }},
	"NOR":  {[]string{"IN1", "IN2"}, func(a []string) string { return "NOT (" + a[0] + " OR " + a[1] + ")" }},
	"NOT":  {[]string{"IN"}, func(a []string) string { return "NOT " + a[0] }},
	"AND3": {[]string{"IN1", "IN2", "IN3"}, func(a []string) string { return "(" + a[0] + " AND " + a[1] + " AND " + a[2] + ")" }},
	"OR3":  {[]string{"IN1", "IN2", "IN3"}, func(a []string) string { return "(" + a[0] + " OR " + a[1] + " OR " + a[2] + ")" }},

	"EQ": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " = " + a[1] + ")" }},
	"NE": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " <> " + a[1] + ")" }},
	"GT": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " > " + a[1] + ")" }},
	"GE": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " >= " + a[1] + ")" }},
	"LT": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " < " + a[1] + ")" }},
	"LE": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " <= " + a[1] + ")" }},
	"RANGE": {[]string{"IN", "LOW", "HIGH"}, func(a []string) string {
		return "((" + a[0] + " >= " + a[1] + ") AND (" + a[0] + " <= " + a[2] + "))"
	}},

	"ADD": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " + " + a[1] + ")" }},
	"SUB": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " - " + a[1] + ")" }},
	"MUL": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " * " + a[1] + ")" }},
	"DIV": {[]string{"IN1", "IN2"}, func(a []string) string { return "(" + a[0] + " / " + a[1] + ")" }},
	"MIN": {[]string{"IN1", "IN2"}, func(a []string) string { return "MIN(" + a[0] + ", " + a[1] + ")" }},
	"MAX": {[]string{"IN1", "IN2"}, func(a []string) string { return "MAX(" + a[0] + ", " + a[1] + ")" }},

	"SEL": {[]string{"G", "IN0", "IN1"}, func(a []string) string { return "SEL(" + a[0] + ", " + a[1] + ", " + a[2] + ")" }},
	"MUX": {[]string{"K", "IN0", "IN1", "IN2", "IN3"}, func(a []string) string {
		return "MUX(" + strings.Join(a, ", ") + ")"
	}},

	"BOOL_TO_INT":  {[]string{"IN"}, func(a []string) string { return "BOOL_TO_INT(" + a[0] + ")" }},
	"BOOL_TO_REAL": {[]string{"IN"}, func(a []string) string { return "BOOL_TO_REAL(" + a[0] + ")" }},
	"INT_TO_BOOL":  {[]string{"IN"}, func(a []string) string { return "INT_TO_BOOL(" + a[0] + ")" }},
	"INT_TO_REAL":  {[]string{"IN"}, func(a []string) string { return "INT_TO_REAL(" + a[0] + ")" }},
	"REAL_TO_INT":  {[]string{"IN"}, func(a []string) string { return "REAL_TO_INT(" + a[0] + ")" }},
	"TRUNC":        {[]string{"IN"}, func(a []string) string { return "TRUNC(" + a[0] + ")" }},
	"ROUND":        {[]string{"IN"}, func(a []string) string { return "ROUND(" + a[0] + ")" }},
}

var stIdent = regexp.MustCompile(`^[A-Za-z_][A-Za-z0-9_]*$`)

// FbdToST 把 FBD 图转换为 ST v0 源码。
func FbdToST(data []byte) (string, []string, error) {
	var doc fbdProgram
	if err := json.Unmarshal(data, &doc); err != nil {
		return "", nil, fmt.Errorf("E_FBD: invalid json: %w", err)
	}
	if doc.Version < 2 {
		return "", nil, fmt.Errorf("E_FBD: not an FBD program (version=%d)", doc.Version)
	}
	if len(doc.Variables) == 0 {
		return "", nil, fmt.Errorf("E_FBD: no variables")
	}

	vars := map[string]fbdVar{}
	var inputs, outputs, internals []string
	for _, v := range doc.Variables {
		n := strings.ToUpper(strings.TrimSpace(v.Name))
		if !stIdent.MatchString(n) {
			return "", nil, fmt.Errorf("E_FBD: invalid variable name %q", v.Name)
		}
		if _, dup := vars[n]; dup {
			return "", nil, fmt.Errorf("E_FBD: duplicate variable %q", n)
		}
		switch v.Dir {
		case "input":
			switch v.DataType {
			case "Bool":
				v.DataType = "BOOL"
			case "Int":
				v.DataType = "INT"
			case "Float":
				v.DataType = "REAL"
			case "String":
				return "", nil, fmt.Errorf("E_FBD: String variable %q not supported by ST v0", n)
			default:
				return "", nil, fmt.Errorf("E_FBD: variable %q unknown type %q", n, v.DataType)
			}
			inputs = append(inputs, n)
		case "output":
			outputs = append(outputs, n)
		case "internal":
			internals = append(internals, n)
		default:
			return "", nil, fmt.Errorf("E_FBD: variable %q bad dir %q", n, v.Dir)
		}
		v.Name = n
		vars[n] = v
	}

	blocks := map[string]fbdBlock{}
	for _, b := range doc.Blocks {
		if !stIdent.MatchString(b.ID) {
			return "", nil, fmt.Errorf("E_FBD: invalid block id %q", b.ID)
		}
		if _, dup := blocks[b.ID]; dup {
			return "", nil, fmt.Errorf("E_FBD: duplicate block id %q", b.ID)
		}
		if _, ok := fbdOps[b.Type]; !ok {
			if _, ok := fbdStateful[b.Type]; !ok {
				return "", nil, fmt.Errorf("E_FBD: block type %q is not supported by controller ST", b.Type)
			}
		}
		blocks[b.ID] = b
	}

	src := map[string]string{}
	targets := map[string]string{}
	for _, w := range doc.Wires {
		to := strings.TrimSpace(w.To)
		from := strings.TrimSpace(w.From)
		if from == "" || to == "" {
			return "", nil, fmt.Errorf("E_FBD: empty wire")
		}
		if strings.Contains(to, ".") {
			parts := strings.SplitN(to, ".", 2)
			b, ok := blocks[parts[0]]
			if !ok {
				return "", nil, fmt.Errorf("E_FBD: wire to unknown block %q", parts[0])
			}
			if !fbdPinOK(b.Type, parts[1]) {
				return "", nil, fmt.Errorf("E_FBD: block %s(%s) has no input pin %q", b.ID, b.Type, parts[1])
			}
			if _, dup := src[to]; dup {
				return "", nil, fmt.Errorf("E_FBD: input %q wired twice", to)
			}
			src[to] = from
		} else {
			n := strings.ToUpper(to)
			if _, ok := vars[n]; !ok {
				return "", nil, fmt.Errorf("E_FBD: wire to unknown variable %q", to)
			}
			if _, dup := targets[n]; dup {
				return "", nil, fmt.Errorf("E_FBD: variable %q assigned twice", n)
			}
			targets[n] = from
		}
	}

	for _, b := range doc.Blocks {
		ins := fbdInputs(b.Type)
		for _, pin := range ins {
			if _, ok := src[b.ID+"."+pin]; !ok {
				return "", nil, fmt.Errorf("E_FBD: block %s(%s) input %s not connected", b.ID, b.Type, pin)
			}
		}
	}

	locals := map[string]string{}
	localName := func(id, pin string) string {
		return "B_" + strings.ToUpper(id) + "_" + strings.ToUpper(pin)
	}
	declLocal := func(name, typ string) { locals[name] = typ }

	fbUpdates := map[string]string{}
	resolving := map[string]bool{}
	var resolveBlock func(id, pin string) (string, error)
	resolveExpr := func(token string) (string, error) {
		if i := strings.IndexByte(token, '.'); i >= 0 {
			return resolveBlock(token[:i], token[i+1:])
		}
		n := strings.ToUpper(token)
		v, ok := vars[n]
		if !ok {
			return "", fmt.Errorf("E_FBD: unknown source %q", token)
		}
		if v.Dir == "output" {
			return "", fmt.Errorf("E_FBD: ST v0 cannot read output variable %q", n)
		}
		return n, nil
	}
	resolveBlock = func(id, pin string) (string, error) {
		b, ok := blocks[id]
		if !ok {
			return "", fmt.Errorf("E_FBD: unknown block %q", id)
		}
		if spec, isState := fbdStateful[b.Type]; isState {
			found := false
			for _, p := range spec.outs {
				if strings.EqualFold(p, pin) {
					found = true
					break
				}
			}
			if !found {
				return "", fmt.Errorf("E_FBD: block %s(%s) has no output pin %q", id, b.Type, pin)
			}
			name := localName(id, pin)
			return name, nil
		}
		op := fbdOps[b.Type]
		if pin != "Out" {
			return "", fmt.Errorf("E_FBD: block %s output pin %q not supported", id, pin)
		}
		key := id + "." + pin
		if resolving[key] {
			fb := localName(id, pin) + "_FB"
			typ := "REAL"
			if t := blocks[id].Type; t == "AND" || t == "OR" || t == "XOR" || t == "NAND" || t == "NOR" || t == "NOT" || t == "AND3" || t == "OR3" || t == "EQ" || t == "NE" || t == "GT" || t == "GE" || t == "LT" || t == "LE" || t == "RANGE" {
				typ = "BOOL"
			}
			declLocal(fb, typ)
			if _, seen := fbUpdates[fb]; !seen {
				fbUpdates[fb] = key
			}
			return fb, nil
		}
		resolving[key] = true
		args := make([]string, 0, len(op.inputs))
		for _, in := range op.inputs {
			v, err := resolveExpr(src[id+"."+in])
			if err != nil {
				return "", err
			}
			args = append(args, v)
		}
		resolving[key] = false
		return op.emit(args), nil
	}

	var state strings.Builder
	for _, b := range doc.Blocks {
		spec, ok := fbdStateful[b.Type]
		if !ok {
			continue
		}
		args := map[string]string{}
		for _, in := range spec.ins {
			v, err := resolveExpr(src[b.ID+"."+in])
			if err != nil {
				return "", nil, err
			}
			args[in] = v
		}
		param := func(name string) string {
			if b.Params != nil {
				if v, ok := b.Params[name]; ok {
					return strconv.FormatFloat(v, 'f', -1, 64)
				}
			}
			return "0"
		}
		id := strings.ToUpper(b.ID)
		l := func(pin string) string { return localName(b.ID, pin) }
		switch b.Type {
		case "TON":
			declLocal(l("RUN"), "BOOL")
			declLocal(l("START"), "DINT")
			declLocal(l("Q"), "BOOL")
			declLocal(l("ET"), "DINT")
			fmt.Fprintf(&state, "IF %s THEN\n  IF NOT %s THEN\n    %s := NOW();\n    %s := TRUE;\n  END_IF;\n  %s := (NOW() - %s) >= %s;\n  %s := NOW() - %s;\nELSE\n  %s := FALSE;\n  %s := FALSE;\nEND_IF;\n",
				args["IN"], l("RUN"), l("START"), l("RUN"), l("Q"), l("START"), param("PT"), l("ET"), l("START"), l("RUN"), l("Q"))
			_ = id
		case "TP":
			declLocal(l("RUN"), "BOOL")
			declLocal(l("START"), "DINT")
			declLocal(l("Q"), "BOOL")
			declLocal(l("ET"), "DINT")
			fmt.Fprintf(&state, "IF %s AND NOT %s THEN\n  %s := NOW();\n  %s := TRUE;\nEND_IF;\n%s := %s AND ((NOW() - %s) < %s);\nIF %s AND NOT %s THEN\n  %s := FALSE;\nEND_IF;\n%s := NOW() - %s;\n",
				args["IN"], l("RUN"), l("START"), l("RUN"), l("Q"), l("RUN"), l("START"), param("PT"), l("RUN"), l("Q"), l("RUN"), l("ET"), l("START"))
		case "TOF":
			declLocal(l("RUN"), "BOOL")
			declLocal(l("START"), "DINT")
			declLocal(l("Q"), "BOOL")
			declLocal(l("ET"), "DINT")
			fmt.Fprintf(&state, "IF %s THEN\n  %s := TRUE;\n  %s := TRUE;\nELSE\n  IF %s THEN\n    %s := NOW();\n    %s := FALSE;\n  END_IF;\n  %s := (NOW() - %s) < %s;\n  %s := NOW() - %s;\nEND_IF;\n",
				args["IN"], l("RUN"), l("Q"), l("RUN"), l("START"), l("RUN"), l("Q"), l("START"), param("PT"), l("ET"), l("START"))
		case "CTU":
			declLocal(l("CV"), "INT")
			declLocal(l("PREV"), "BOOL")
			declLocal(l("Q"), "BOOL")
			fmt.Fprintf(&state, "IF %s THEN\n  %s := 0;\nEND_IF;\nIF %s AND NOT %s THEN\n  %s := %s + 1;\nEND_IF;\n%s := %s;\n%s := %s >= %s;\n",
				args["R"], l("CV"), args["CU"], l("PREV"), l("CV"), l("CV"), l("PREV"), args["CU"], l("Q"), l("CV"), param("PV"))
		case "CTD":
			declLocal(l("CV"), "INT")
			declLocal(l("PREV"), "BOOL")
			declLocal(l("Q"), "BOOL")
			fmt.Fprintf(&state, "IF %s THEN\n  %s := %s;\nEND_IF;\nIF %s AND NOT %s THEN\n  %s := %s - 1;\nEND_IF;\n%s := %s;\n%s := %s <= 0;\n",
				args["LD"], l("CV"), param("PV"), args["CD"], l("PREV"), l("CV"), l("CV"), l("PREV"), args["CD"], l("Q"), l("CV"))
		case "R_TRIG":
			declLocal(l("PREV"), "BOOL")
			declLocal(l("Q"), "BOOL")
			fmt.Fprintf(&state, "%s := %s AND NOT %s;\n%s := %s;\n", l("Q"), args["CLK"], l("PREV"), l("PREV"), args["CLK"])
		case "F_TRIG":
			declLocal(l("PREV"), "BOOL")
			declLocal(l("Q"), "BOOL")
			fmt.Fprintf(&state, "%s := NOT %s AND %s;\n%s := %s;\n", l("Q"), args["CLK"], l("PREV"), l("PREV"), args["CLK"])
		case "SR":
			declLocal(l("Q1"), "BOOL")
			declLocal(l("Q2"), "BOOL")
			fmt.Fprintf(&state, "IF %s THEN\n  %s := TRUE;\nELSIF %s THEN\n  %s := FALSE;\nEND_IF;\n%s := NOT %s;\n",
				args["S1"], l("Q1"), args["R"], l("Q1"), l("Q2"), l("Q1"))
		case "RS":
			declLocal(l("Q1"), "BOOL")
			declLocal(l("Q2"), "BOOL")
			fmt.Fprintf(&state, "IF %s THEN\n  %s := FALSE;\nELSIF %s THEN\n  %s := TRUE;\nEND_IF;\n%s := NOT %s;\n",
				args["R1"], l("Q1"), args["S"], l("Q1"), l("Q2"), l("Q1"))
		}
	}

	// 预解析所有块：提前发现反馈环并声明 FB 变量（必须在写 VAR 之前）。
	for id := range blocks {
		if _, isState := fbdStateful[blocks[id].Type]; isState {
			continue
		}
		if _, err := resolveBlock(id, "Out"); err != nil {
			return "", nil, err
		}
	}

	var b strings.Builder
	progID := strings.ToUpper(doc.ID)
	if !stIdent.MatchString(progID) {
		progID = "FBD_PROGRAM"
	}
	fmt.Fprintf(&b, "PROGRAM %s\n", progID)
	b.WriteString("VAR_INPUT\n")
	for _, n := range inputs {
		fmt.Fprintf(&b, "  %s : %s;\n", n, vars[n].DataType)
	}
	b.WriteString("END_VAR\nVAR_OUTPUT\n")
	for _, n := range outputs {
		fmt.Fprintf(&b, "  %s : %s;\n", n, outType(vars[n].DataType))
	}
	b.WriteString("END_VAR\n")
	if len(locals) > 0 || len(internals) > 0 {
		b.WriteString("VAR\n")
		for _, n := range internals {
			fmt.Fprintf(&b, "  %s : %s;\n", n, outType(vars[n].DataType))
		}
		names := make([]string, 0, len(locals))
		for n := range locals {
			names = append(names, n)
		}
		sort.Strings(names)
		for _, n := range names {
			fmt.Fprintf(&b, "  %s : %s;\n", n, locals[n])
		}
		b.WriteString("END_VAR\n")
	}
	b.WriteString(state.String())

	warn := []string{}
	for _, n := range append(append([]string{}, outputs...), internals...) {
		s, ok := targets[n]
		if !ok {
			if fbdContains(outputs, n) {
				return "", nil, fmt.Errorf("E_FBD: output %q is not wired", n)
			}
			warn = append(warn, fmt.Sprintf("internal %s not wired; left as static variable", n))
			continue
		}
		e, err := resolveExpr(s)
		if err != nil {
			return "", nil, err
		}
		fmt.Fprintf(&b, "%s := %s;\n", n, e)
	}

	fbNames := make([]string, 0, len(fbUpdates))
	for n := range fbUpdates {
		fbNames = append(fbNames, n)
	}
	sort.Strings(fbNames)
	for _, fb := range fbNames {
		key := fbUpdates[fb]
		parts := strings.SplitN(key, ".", 2)
		resolving = map[string]bool{}
		expr, err := resolveBlock(parts[0], parts[1])
		if err != nil {
			return "", nil, err
		}
		fmt.Fprintf(&b, "%s := %s;\n", fb, expr)
	}

	for id := range blocks {
		if _, err := resolveBlock(id, "Out"); err != nil {
			// 状态块没有 Out，只校验组合块；状态块输出已在上面处理。
			if _, isState := fbdStateful[blocks[id].Type]; !isState {
				return "", nil, err
			}
		}
	}
	b.WriteString("END_PROGRAM\n")
	return b.String(), warn, nil
}

func fbdInputs(typ string) []string {
	if spec, ok := fbdStateful[typ]; ok {
		return spec.ins
	}
	if op, ok := fbdOps[typ]; ok {
		return op.inputs
	}
	return nil
}

func fbdPinOK(typ, pin string) bool {
	for _, p := range fbdInputs(typ) {
		if strings.EqualFold(p, pin) {
			return true
		}
	}
	return false
}

func outType(t string) string {
	switch strings.ToUpper(t) {
	case "BOOL", "INT":
		return strings.ToUpper(t)
	default:
		return "REAL"
	}
}

func fbdContains(list []string, s string) bool {
	for _, v := range list {
		if v == s {
			return true
		}
	}
	return false
}

// CompileFbdProgram 接收 FBD JSON，返回等价 ST 源码（不落库、不下载）。
