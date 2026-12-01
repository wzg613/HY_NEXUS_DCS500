package compiler

import "fmt"

type Severity int

const (
	Error Severity = iota
	Warning
)

type Diagnostic struct {
	Severity Severity
	Line     int
	Col      int
	Code     string
	Message  string
}

func (d Diagnostic) Error() string {
	return fmt.Sprintf("%d:%d: %s: %s", d.Line, d.Col, d.Code, d.Message)
}

type Diagnostics []Diagnostic

func (ds Diagnostics) HasErrors() bool {
	for _, d := range ds {
		if d.Severity == Error {
			return true
		}
	}
	return false
}
