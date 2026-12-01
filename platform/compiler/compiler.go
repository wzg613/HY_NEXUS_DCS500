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
	if diags.HasErrors() {
		return Result{Pou: pou, Diagnostics: diags}
	}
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
