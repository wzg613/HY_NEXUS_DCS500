package compiler

import "strings"

type Lexer struct {
	src  []rune
	pos  int
	line int
	col  int
	diag Diagnostics
}

func NewLexer(src string) *Lexer {
	return &Lexer{src: []rune(src), line: 1, col: 1}
}

func (l *Lexer) Diagnostics() Diagnostics { return l.diag }

func (l *Lexer) peek() rune {
	if l.pos >= len(l.src) {
		return 0
	}
	return l.src[l.pos]
}

func (l *Lexer) advance() rune {
	r := l.peek()
	l.pos++
	if r == '\n' {
		l.line++
		l.col = 1
	} else {
		l.col++
	}
	return r
}

func (l *Lexer) skip() {
	for l.pos < len(l.src) {
		r := l.peek()
		if r == ' ' || r == '\t' || r == '\r' || r == '\n' {
			l.advance()
			continue
		}
		if r == '/' && l.pos+1 < len(l.src) && l.src[l.pos+1] == '/' {
			for l.pos < len(l.src) && l.peek() != '\n' {
				l.advance()
			}
			continue
		}
		if r == '(' && l.pos+1 < len(l.src) && l.src[l.pos+1] == '*' {
			l.advance()
			l.advance()
			for l.pos+1 < len(l.src) && !(l.peek() == '*' && l.src[l.pos+1] == ')') {
				l.advance()
			}
			if l.pos+1 < len(l.src) {
				l.advance()
				l.advance()
			}
			continue
		}
		break
	}
}

func (l *Lexer) Next() Token {
	l.skip()
	line, col := l.line, l.col
	if l.pos >= len(l.src) {
		return Token{Kind: TokEOF, Line: line, Col: col}
	}
	r := l.peek()
	if isIdentStart(r) {
		var b strings.Builder
		for l.pos < len(l.src) && isIdentPart(l.peek()) {
			b.WriteRune(l.advance())
		}
		text := b.String()
		if IsKeyword(strings.ToUpper(text)) {
			return Token{Kind: TokKeyword, Text: strings.ToUpper(text), Line: line, Col: col}
		}
		return Token{Kind: TokIdent, Text: text, Line: line, Col: col}
	}
	if isDigit(r) {
		var b strings.Builder
		for l.pos < len(l.src) && (isDigit(l.peek()) || l.peek() == '_' || (l.peek() == '.' && !(l.pos+1 < len(l.src) && l.src[l.pos+1] == '.'))) {
			b.WriteRune(l.advance())
		}
		return Token{Kind: TokNumber, Text: b.String(), Line: line, Col: col}
	}
	if r == '\'' {
		l.advance()
		var b strings.Builder
		for l.pos < len(l.src) && l.peek() != '\'' {
			b.WriteRune(l.advance())
		}
		if l.peek() == '\'' {
			l.advance()
		}
		return Token{Kind: TokString, Text: b.String(), Line: line, Col: col}
	}
	two := ""
	if l.pos+1 < len(l.src) {
		two = string([]rune{r, l.src[l.pos+1]})
	}
	for _, op := range []string{":=", "<=", ">=", "<>", "**", ".."} {
		if two == op {
			l.advance()
			l.advance()
			return Token{Kind: TokOp, Text: op, Line: line, Col: col}
		}
	}
	l.advance()
	return Token{Kind: TokOp, Text: string(r), Line: line, Col: col}
}

func isIdentStart(r rune) bool { return r == '_' || (r >= 'A' && r <= 'Z') || (r >= 'a' && r <= 'z') }
func isIdentPart(r rune) bool  { return isIdentStart(r) || isDigit(r) }
func isDigit(r rune) bool      { return r >= '0' && r <= '9' }
