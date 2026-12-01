// ncc：Nexus DCS 新编译器 CLI（P0 验证用）。
package main

import (
	"flag"
	"fmt"
	"os"

	"nexus-dcs/compiler"
)

func main() {
	out := flag.String("o", "out.nsc", "output package")
	flag.Parse()
	if flag.NArg() < 1 {
		fmt.Fprintln(os.Stderr, "usage: ncc [-o out.nsc] file.st")
		os.Exit(2)
	}
	src, err := os.ReadFile(flag.Arg(0))
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	r := compiler.Compile(string(src))
	for _, d := range r.Diagnostics {
		fmt.Fprintln(os.Stderr, d.Error())
	}
	if r.Diagnostics.HasErrors() {
		os.Exit(1)
	}
	pkg, err := (compiler.NSCBackend{}).Emit(r.IR)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	if err := os.WriteFile(*out, pkg, 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	fmt.Printf("ok: %s (%d bytes, %d instr)\n", *out, len(pkg), len(r.IR.Instrs))
}
