package compiler

// Result 编译结果。
type Result struct {
	Pou         *Pou
	IR          *IR
	Diagnostics Diagnostics
}

// Compile 解析 ST 源码并生成 IR（不包含目标代码）。
func Compile(src string) Result {
	p := NewParser(src)
	pou, diags := p.Parse()
	diags = append(diags, p.lex.Diagnostics()...)
	return compilePou(pou, diags)
}

func compilePou(pou *Pou, diags Diagnostics) Result {
	if diags.HasErrors() {
		return Result{Pou: pou, Diagnostics: diags}
	}
	diags = append(diags, checkTypes(pou)...)
	ir, ldiags := lower(pou, diags)
	diags = ldiags
	if ir != nil {
		diags = append(diags, irDiags(ir)...)
	}
	return Result{Pou: pou, IR: ir, Diagnostics: diags}
}

func irDiags(ir *IR) Diagnostics {
	return nil
}

// CompileUnit 编译多个 POU（FB/FC/PROGRAM），并对 PROGRAM 做 FB/FC 内联。
func CompileUnit(sources []string) ([]Result, Diagnostics) {
	defs := map[string]*Pou{}
	type parsed struct {
		pou   *Pou
		diags Diagnostics
	}
	var ps []parsed
	var all Diagnostics
	for _, src := range sources {
		p := NewParser(src)
		pou, ds := p.Parse()
		ds = append(ds, p.lex.Diagnostics()...)
		ps = append(ps, parsed{pou, ds})
		if pou.Name != "" {
			defs[pou.Name] = pou
		}
	}
	var out []Result
	for _, p := range ps {
		if p.pou.Kind == Program && !p.diags.HasErrors() {
			expanded, ed := Expand(p.pou, defs)
			p.pou = expanded
			p.diags = append(p.diags, ed...)
		}
		r := compilePou(p.pou, p.diags)
		out = append(out, r)
		all = append(all, r.Diagnostics...)
	}
	return out, all
}
