package compiler

import (
	"encoding/binary"
	"errors"
	"hash/crc32"
	"math"
)

// NSC 包格式（与 src/ctrl/stc/program_package.cpp 一致）：
// magic "NSB1" | version u16 | localCount u16 | inputCount u32 |
// outputCount u32 | instrCount u32 | payloadBytes u32 | code[instr] | crc32 u32
const nscHeaderSize = 28
const nscVersion = 1

type vmInstr struct {
	op  byte
	arg uint32
	imm float64
}

func encodeNSC(pou *Pou, ir *IR) ([]byte, error) {
	if len(ir.Instrs) == 0 {
		return nil, errors.New("E_NSC: empty program")
	}
	idx := map[string]uint32{}
	scope := map[string]VarScope{}
	in, out, local := uint32(0), uint32(0), uint32(0)
	for _, v := range ir.Vars {
		scope[v.Name] = v.Scope
		switch v.Scope {
		case ScopeInput:
			idx[v.Name] = in
			in++
		case ScopeOutput:
			idx[v.Name] = out
			out++
		default:
			idx[v.Name] = local
			local++
		}
	}
	base := 0
	var prologue []vmInstr
	hiddenIdx := local
	if len(ir.InitLocals) > 0 {
		hidden := local
		local++
		base = 5 + 2*len(ir.InitLocals)
		prologue = append(prologue,
			vmInstr{op: 4, arg: hidden},        // LoadLocal init_done
			vmInstr{op: 15, arg: 3},            // Jz init
			vmInstr{op: 14, arg: uint32(base)}, // Jmp body
			vmInstr{op: 1, imm: 1},             // init: PushConst 1
			vmInstr{op: 5, arg: hidden},        // StoreLocal init_done
		)
		for _, init := range ir.InitLocals {
			v, err := EvalConst(init.Value)
			if err != nil {
				return nil, err
			}
			prologue = append(prologue, vmInstr{op: 1, imm: v}, vmInstr{op: 5, arg: idx[init.Name]})
		}
	}
	labels := map[string]int{}
	pc := 0
	for _, ins := range ir.Instrs {
		if ins.Op == OpLabel {
			labels[ins.Label] = base + pc
			continue
		}
		pc++
	}

	var code []vmInstr
	for _, ins := range ir.Instrs {
		switch ins.Op {
		case OpLabel:
			continue
		case OpConst:
			v, err := parseConst(ins.Value)
			if err != nil {
				return nil, err
			}
			code = append(code, vmInstr{op: 1, imm: v}) // PushConst
		case OpLoad:
			op := byte(2) // LoadIn
			if scope[ins.Name] != ScopeInput && scope[ins.Name] != ScopeOutput {
				op = 4
			} // LoadLocal
			code = append(code, vmInstr{op: op, arg: idx[ins.Name]})
		case OpStore:
			op := byte(3) // StoreOut
			if scope[ins.Name] != ScopeOutput {
				op = 5
			} // StoreLocal
			code = append(code, vmInstr{op: op, arg: idx[ins.Name]})
		case OpAdd:
			code = append(code, vmInstr{op: 6})
		case OpSub:
			code = append(code, vmInstr{op: 7})
		case OpMul:
			code = append(code, vmInstr{op: 8})
		case OpDiv:
			code = append(code, vmInstr{op: 9})
		case OpCmp:
			switch ins.Name {
			case "<":
				code = append(code, vmInstr{op: 12}) // CmpLt
			case "=":
				code = append(code, vmInstr{op: 13}) // CmpEq
			case ">":
				code = append(code, vmInstr{op: 16}, vmInstr{op: 12}) // Swap, CmpLt
			default:
				return nil, errors.New("E_NSC: comparison not supported: " + ins.Name)
			}
		case OpJump:
			t, ok := labels[ins.Label]
			if !ok {
				return nil, errors.New("E_NSC: unknown label " + ins.Label)
			}
			code = append(code, vmInstr{op: 14, arg: uint32(t)}) // Jmp
		case OpJumpIfZero:
			t, ok := labels[ins.Label]
			if !ok {
				return nil, errors.New("E_NSC: unknown label " + ins.Label)
			}
			code = append(code, vmInstr{op: 15, arg: uint32(t)}) // Jz
		default:
			return nil, errors.New("E_NSC: unsupported IR op " + string(ins.Op))
		}
	}
	code = append(code, vmInstr{op: 0}) // Halt

	code = append(prologue, code...)
	totalLocals := local
	mask := make([]byte, (totalLocals+7)/8)
	hasMask := false
	for _, v := range ir.Vars {
		if v.Retain && v.Scope != ScopeInput && v.Scope != ScopeOutput {
			mask[idx[v.Name]/8] |= 1 << (idx[v.Name] % 8)
			hasMask = true
		}
	}
	if len(ir.InitLocals) > 0 {
		mask[hiddenIdx/8] |= 1 << (hiddenIdx % 8)
		hasMask = true
	}
	version := uint16(1)
	if hasMask {
		version = 2
	} else {
		mask = nil
	}
	payload := len(code)*16 + len(mask)
	outBytes := make([]byte, nscHeaderSize+payload)
	copy(outBytes[0:4], []byte("NSB1"))
	binary.LittleEndian.PutUint16(outBytes[4:6], version)
	binary.LittleEndian.PutUint16(outBytes[6:8], uint16(local))
	binary.LittleEndian.PutUint32(outBytes[8:12], in)
	binary.LittleEndian.PutUint32(outBytes[12:16], out)
	binary.LittleEndian.PutUint32(outBytes[16:20], uint32(len(code)))
	binary.LittleEndian.PutUint32(outBytes[20:24], uint32(payload))
	off := nscHeaderSize
	for _, c := range code {
		outBytes[off] = c.op
		outBytes[off+1], outBytes[off+2], outBytes[off+3] = 0, 0, 0
		binary.LittleEndian.PutUint32(outBytes[off+4:off+8], c.arg)
		binary.LittleEndian.PutUint64(outBytes[off+8:off+16], math.Float64bits(c.imm))
		off += 16
	}
	copy(outBytes[nscHeaderSize+len(code)*16:], mask)
	crc := crc32.ChecksumIEEE(outBytes[nscHeaderSize:])
	binary.LittleEndian.PutUint32(outBytes[24:28], crc)
	return outBytes, nil
}

func parseConst(s string) (float64, error) {
	switch s {
	case "TRUE":
		return 1, nil
	case "FALSE":
		return 0, nil
	}
	var v float64
	if _, err := fmtSscan(s, &v); err != nil {
		return 0, errors.New("E_NSC: bad constant " + s)
	}
	return v, nil
}
