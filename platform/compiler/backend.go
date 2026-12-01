package compiler

import "errors"

// Backend 目标代码生成接口。
// P0 只实现 backend-nsc（现有控制器 VM 字节码）。
type Backend interface {
	Name() string
	Emit(ir *IR) ([]byte, error)
}

var ErrBackendNotImplemented = errors.New("backend not implemented")

// NSCBackend 现有控制器 VM 字节码后端（P0 实现）。
type NSCBackend struct{}

func (NSCBackend) Name() string { return "nsc" }

func (NSCBackend) Emit(ir *IR) ([]byte, error) {
	if ir == nil {
		return nil, ErrBackendNotImplemented
	}
	return encodeNSC(&Pou{Vars: ir.Vars}, ir)
}
