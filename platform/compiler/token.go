package compiler

// Kind 词法类别。
type Kind int

const (
	TokEOF Kind = iota
	TokIdent
	TokNumber
	TokString
	TokOp
	TokKeyword
)

type Token struct {
	Kind Kind
	Text string
	Line int
	Col  int
}

var keywords = map[string]bool{
	"PROGRAM": true, "END_PROGRAM": true,
	"FUNCTION_BLOCK": true, "END_FUNCTION_BLOCK": true,
	"FUNCTION": true, "END_FUNCTION": true,
	"VAR": true, "VAR_INPUT": true, "VAR_OUTPUT": true, "VAR_IN_OUT": true,
	"VAR_TEMP": true, "VAR_STAT": true, "END_VAR": true,
	"IF": true, "THEN": true, "ELSIF": true, "ELSE": true, "END_IF": true,
	"TRUE": true, "FALSE": true, "AND": true, "OR": true, "XOR": true, "NOT": true,
	"MOD": true,
}

func IsKeyword(s string) bool { return keywords[s] }
