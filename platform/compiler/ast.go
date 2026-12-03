package compiler

type PouKind string

const (
	Program       PouKind = "PROGRAM"
	FunctionBlock PouKind = "FUNCTION_BLOCK"
	Function      PouKind = "FUNCTION"
)

type VarScope string

const (
	ScopeInput  VarScope = "VAR_INPUT"
	ScopeOutput VarScope = "VAR_OUTPUT"
	ScopeInOut  VarScope = "VAR_IN_OUT"
	ScopeLocal  VarScope = "VAR"
)

type VarDecl struct {
	Name   string
	Type   string
	Scope  VarScope
	Init   string
	Retain bool
}

type Expr interface{ expr() }

type Ident struct{ Name string }
type Literal struct {
	Text  string
	IsInt bool
}
type Binary struct {
	Op    string
	Left  Expr
	Right Expr
}
type Unary struct {
	Op   string
	Expr Expr
}
type Call struct {
	Name string
	Args []Expr
}
type Index struct {
	Name  string
	Index Expr
}

func (*Ident) expr()   {}
func (*Literal) expr() {}
func (*Binary) expr()  {}
func (*Unary) expr()   {}
func (*Call) expr()    {}
func (*Index) expr()   {}

type Stmt interface{ stmt() }

type Assign struct {
	Line   int
	Target string
	Index  Expr
	Value  Expr
}
type If struct {
	Line int
	Cond Expr
	Then []Stmt
	Else []Stmt
}
type For struct {
	Line int
	Var  string
	From Expr
	To   Expr
	By   Expr
	Body []Stmt
}
type ExprStmt struct {
	Line int
	Expr Expr
}

func (*Assign) stmt()   {}
func (*If) stmt()       {}
func (*For) stmt()      {}
func (*ExprStmt) stmt() {}

type Pou struct {
	Name    string
	Kind    PouKind
	Vars    []VarDecl
	Stmts   []Stmt
	Returns string
}
