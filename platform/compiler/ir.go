package compiler

type Op string

const (
	OpConst      Op = "const"
	OpLoad       Op = "load"
	OpStore      Op = "store"
	OpAdd        Op = "add"
	OpSub        Op = "sub"
	OpMul        Op = "mul"
	OpDiv        Op = "div"
	OpMod        Op = "mod"
	OpNeg        Op = "neg"
	OpNot        Op = "not"
	OpCmp        Op = "cmp"
	OpCall       Op = "call"
	OpPop        Op = "pop"
	OpJump       Op = "jump"
	OpJumpIfZero Op = "jump_if_zero"
	OpLabel      Op = "label"
)

type Instr struct {
	Op    Op
	Name  string
	Value string
	Args  int
	Label string
}

type IR struct {
	Pou    string
	Kind   PouKind
	Vars   []VarDecl
	Instrs []Instr
}
