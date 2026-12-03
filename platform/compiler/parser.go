package compiler

import (
	"fmt"
	"strconv"
	"strings"
)

type Parser struct {
	lex  *Lexer
	tok  Token
	diag Diagnostics
}

func NewParser(src string) *Parser {
	p := &Parser{lex: NewLexer(src)}
	p.next()
	return p
}

func (p *Parser) next() { p.tok = p.lex.Next() }

func (p *Parser) err(code, msg string) {
	p.diag = append(p.diag, Diagnostic{Severity: Error, Line: p.tok.Line, Col: p.tok.Col, Code: code, Message: msg})
}

func (p *Parser) expect(kind Kind, text string) bool {
	if p.tok.Kind != kind || (text != "" && p.tok.Text != text) {
		p.err("E_SYNTAX", "expect "+text+", got "+p.tok.Text)
		return false
	}
	p.next()
	return true
}

func (p *Parser) Parse() (*Pou, Diagnostics) {
	pou := &Pou{}
	switch p.tok.Text {
	case "PROGRAM":
		pou.Kind = Program
	case "FUNCTION_BLOCK":
		pou.Kind = FunctionBlock
	case "FUNCTION":
		pou.Kind = Function
	default:
		p.err("E_HEADER", "expect PROGRAM/FUNCTION_BLOCK/FUNCTION")
		return pou, p.diag
	}
	p.next()
	if p.tok.Kind != TokIdent {
		p.err("E_NAME", "expect POU name")
		return pou, p.diag
	}
	pou.Name = p.tok.Text
	p.next()
	if pou.Kind == Function {
		if p.tok.Text == ":" {
			p.next()
			pou.Returns = p.tok.Text
			p.next()
		}
	}
	if p.tok.Text == ";" {
		p.next()
	}

	for p.tok.Text == "VAR" || p.tok.Text == "VAR_INPUT" || p.tok.Text == "VAR_OUTPUT" || p.tok.Text == "VAR_IN_OUT" {
		scope := ScopeLocal
		switch p.tok.Text {
		case "VAR_INPUT":
			scope = ScopeInput
		case "VAR_OUTPUT":
			scope = ScopeOutput
		case "VAR_IN_OUT":
			scope = ScopeInOut
		}
		p.next()
		retain := false
		if p.tok.Text == "RETAIN" {
			retain = true
			p.next()
		} else if p.tok.Text == "CONSTANT" {
			p.next()
		}
		for p.tok.Kind != TokEOF && p.tok.Text != "END_VAR" {
			if p.tok.Kind != TokIdent {
				p.err("E_VAR", "expect variable name")
				p.next()
				continue
			}
			name := p.tok.Text
			p.next()
			if p.tok.Text != ":" {
				p.err("E_VAR", "expect ':' after "+name)
				p.next()
				continue
			}
			p.next()
			typ := p.tok.Text
			if strings.EqualFold(typ, "ARRAY") {
				p.next()
				if p.expect(TokOp, "[") {
					low := p.tok.Text
					p.next()
					p.expect(TokOp, "..")
					high := p.tok.Text
					p.next()
					p.expect(TokOp, "]")
					p.expect(TokIdent, "OF")
					base := p.tok.Text
					p.next()
					typ = fmt.Sprintf("ARRAY[%s..%s] OF %s", low, high, base)
				}
			} else {
				p.next()
			}
			init := ""
			if p.tok.Text == ":=" {
				p.next()
				depth := 0
				for p.tok.Kind != TokEOF {
					if p.tok.Text == ";" && depth == 0 {
						break
					}
					if p.tok.Text == "(" {
						depth++
					}
					if p.tok.Text == ")" && depth > 0 {
						depth--
					}
					init += p.tok.Text
					p.next()
				}
			}
			pou.Vars = append(pou.Vars, VarDecl{Name: name, Type: typ, Scope: scope, Init: init, Retain: retain})
			if p.tok.Text == ";" {
				p.next()
			}
		}
		p.expect(TokKeyword, "END_VAR")
	}

	for p.tok.Kind != TokEOF && p.tok.Text != "END_PROGRAM" && p.tok.Text != "END_FUNCTION_BLOCK" && p.tok.Text != "END_FUNCTION" {
		if p.tok.Text == ";" {
			p.next()
			continue
		}
		if s := p.parseStmt(); s != nil {
			pou.Stmts = append(pou.Stmts, s)
		}
	}
	if len(p.diag) == 0 {
		var ds Diagnostics
		pou.Stmts, ds = unrollStmts(pou.Stmts)
		p.diag = append(p.diag, ds...)
	}
	return pou, p.diag
}

func (p *Parser) parseStmt() Stmt {
	line := p.tok.Line
	if p.tok.Text == "IF" {
		p.next()
		cond := p.parseExpr()
		if !p.expect(TokKeyword, "THEN") {
			return nil
		}
		var then, els []Stmt
		for p.tok.Kind != TokEOF && p.tok.Text != "END_IF" && p.tok.Text != "ELSE" && p.tok.Text != "ELSIF" {
			if s := p.parseStmt(); s != nil {
				then = append(then, s)
			}
		}
		if p.tok.Text == "ELSE" {
			p.next()
			for p.tok.Kind != TokEOF && p.tok.Text != "END_IF" {
				if s := p.parseStmt(); s != nil {
					els = append(els, s)
				}
			}
		}
		p.expect(TokKeyword, "END_IF")
		return &If{Line: line, Cond: cond, Then: then, Else: els}
	}
	if p.tok.Text == "FOR" {
		p.next()
		if p.tok.Kind != TokIdent {
			p.err("E_FOR", "expect loop variable")
			return nil
		}
		v := p.tok.Text
		p.next()
		if !p.expect(TokOp, ":=") {
			return nil
		}
		from := p.parseExpr()
		if p.tok.Text != "TO" {
			p.err("E_FOR", "expect TO")
			return nil
		}
		p.next()
		to := p.parseExpr()
		var by Expr = &Literal{Text: "1", IsInt: true}
		if p.tok.Text == "BY" {
			p.next()
			by = p.parseExpr()
		}
		if p.tok.Text != "DO" {
			p.err("E_FOR", "expect DO")
			return nil
		}
		p.next()
		var body []Stmt
		for p.tok.Kind != TokEOF && p.tok.Text != "END_FOR" {
			if s := p.parseStmt(); s != nil {
				body = append(body, s)
			}
		}
		p.next()
		return &For{Line: line, Var: v, From: from, To: to, By: by, Body: body}
	}
	if p.tok.Kind != TokIdent {
		p.err("E_STMT", "expect statement, got "+p.tok.Text)
		p.next()
		return nil
	}
	name := p.parseNameRef()
	var idx Expr
	if p.tok.Text == "[" {
		p.next()
		idx = p.parseExpr()
		p.expect(TokOp, "]")
	}
	if p.tok.Text == ":=" {
		p.next()
		v := p.parseExpr()
		p.expect(TokOp, ";")
		return &Assign{Line: line, Target: name, Index: idx, Value: v}
	}
	if p.tok.Text == "(" {
		call := p.parseCall(name)
		p.expect(TokOp, ";")
		return &ExprStmt{Line: line, Expr: call}
	}
	p.err("E_STMT", "expect ':=' after "+name)
	p.next()
	return nil
}

func (p *Parser) parseNameRef() string {
	name := p.tok.Text
	p.next()
	for p.tok.Text == "." {
		p.next()
		if p.tok.Kind != TokIdent {
			p.err("E_NAME", "expect member name")
			break
		}
		name += "." + p.tok.Text
		p.next()
	}
	return name
}

func (p *Parser) parseExpr() Expr { return p.parseBinary(0) }

var prec = map[string]int{
	"OR": 1, "XOR": 2, "AND": 3,
	"=": 4, "<>": 4, "<": 4, ">": 4, "<=": 4, ">=": 4,
	"+": 5, "-": 5, "*": 6, "/": 6, "MOD": 6,
}

func (p *Parser) parseBinary(min int) Expr {
	left := p.parseUnary()
	for {
		op := p.tok.Text
		pr, ok := prec[op]
		if !ok || pr < min {
			break
		}
		p.next()
		right := p.parseBinary(pr + 1)
		left = &Binary{Op: op, Left: left, Right: right}
	}
	return left
}

func (p *Parser) parseUnary() Expr {
	if p.tok.Text == "NOT" || p.tok.Text == "-" {
		op := p.tok.Text
		p.next()
		return &Unary{Op: op, Expr: p.parseUnary()}
	}
	return p.parsePrimary()
}

func (p *Parser) parsePrimary() Expr {
	switch p.tok.Kind {
	case TokNumber:
		text := p.tok.Text
		p.next()
		_, err := strconv.ParseFloat(text, 64)
		return &Literal{Text: text, IsInt: err == nil && !containsDot(text)}
	case TokIdent:
		name := p.parseNameRef()
		if p.tok.Text == "(" {
			return p.parseCall(name)
		}
		if p.tok.Text == "[" {
			p.next()
			idx := p.parseExpr()
			p.expect(TokOp, "]")
			return &Index{Name: name, Index: idx}
		}
		return &Ident{Name: name}
	case TokKeyword:
		if p.tok.Text == "TRUE" || p.tok.Text == "FALSE" {
			t := p.tok.Text
			p.next()
			return &Literal{Text: t}
		}
	case TokOp:
		if p.tok.Text == "(" {
			p.next()
			e := p.parseExpr()
			p.expect(TokOp, ")")
			return e
		}
	}
	p.err("E_EXPR", "unexpected token "+p.tok.Text)
	p.next()
	return &Literal{Text: "0", IsInt: true}
}

func (p *Parser) parseCall(name string) Expr {
	p.expect(TokOp, "(")
	call := &Call{Name: name}
	if p.tok.Text != ")" {
		for {
			call.Args = append(call.Args, p.parseExpr())
			if p.tok.Text != "," {
				break
			}
			p.next()
		}
	}
	p.expect(TokOp, ")")
	return call
}

func containsDot(s string) bool {
	for _, r := range s {
		if r == '.' {
			return true
		}
	}
	return false
}

// Parse 导出解析入口。
func Parse(src string) (*Pou, Diagnostics) {
	p := NewParser(src)
	pou, ds := p.Parse()
	return pou, append(ds, p.lex.Diagnostics()...)
}
