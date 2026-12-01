package compiler

import (
	"errors"
	"strconv"
	"strings"
)

// EvalConst 计算简单常量表达式：数字/TRUE/FALSE、+ - * /、括号。
func EvalConst(s string) (float64, error) {
	p := &constParser{src: strings.TrimSpace(s)}
	v, err := p.expr(0)
	if err != nil {
		return 0, err
	}
	p.skip()
	if p.pos != len(p.src) {
		return 0, errors.New("E_CONST: trailing input")
	}
	return v, nil
}

type constParser struct {
	src string
	pos int
}

func (p *constParser) skip() {
	for p.pos < len(p.src) && (p.src[p.pos] == ' ' || p.src[p.pos] == '\t') {
		p.pos++
	}
}

func (p *constParser) expr(min int) (float64, error) {
	left, err := p.unary()
	if err != nil {
		return 0, err
	}
	for {
		p.skip()
		if p.pos >= len(p.src) {
			break
		}
		op := p.src[p.pos]
		prec := 0
		switch op {
		case '+', '-':
			prec = 1
		case '*', '/':
			prec = 2
		default:
			return left, nil
		}
		if prec < min {
			break
		}
		p.pos++
		right, err := p.expr(prec + 1)
		if err != nil {
			return 0, err
		}
		switch op {
		case '+':
			left += right
		case '-':
			left -= right
		case '*':
			left *= right
		case '/':
			if right == 0 {
				return 0, errors.New("E_CONST: div by zero")
			}
			left /= right
		}
	}
	return left, nil
}

func (p *constParser) unary() (float64, error) {
	p.skip()
	if p.pos < len(p.src) && (p.src[p.pos] == '-' || p.src[p.pos] == '+') {
		op := p.src[p.pos]
		p.pos++
		v, err := p.unary()
		if err != nil {
			return 0, err
		}
		if op == '-' {
			return -v, nil
		}
		return v, nil
	}
	return p.primary()
}

func (p *constParser) primary() (float64, error) {
	p.skip()
	if p.pos >= len(p.src) {
		return 0, errors.New("E_CONST: empty")
	}
	if p.src[p.pos] == '(' {
		p.pos++
		v, err := p.expr(0)
		if err != nil {
			return 0, err
		}
		p.skip()
		if p.pos >= len(p.src) || p.src[p.pos] != ')' {
			return 0, errors.New("E_CONST: missing )")
		}
		p.pos++
		return v, nil
	}
	start := p.pos
	for p.pos < len(p.src) && (isDigit(rune(p.src[p.pos])) || p.src[p.pos] == '.' || p.src[p.pos] == '_') {
		p.pos++
	}
	if start == p.pos {
		word := ""
		for p.pos < len(p.src) && isIdentPart(rune(p.src[p.pos])) {
			word += string(p.src[p.pos])
			p.pos++
		}
		switch strings.ToUpper(word) {
		case "TRUE":
			return 1, nil
		case "FALSE":
			return 0, nil
		}
		return 0, errors.New("E_CONST: bad token " + word)
	}
	return strconv.ParseFloat(strings.ReplaceAll(p.src[start:p.pos], "_", ""), 64)
}
