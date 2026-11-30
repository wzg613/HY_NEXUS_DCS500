#include "st_compiler.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace stc {

const char* ToString(VarType type) noexcept {
  switch (type) {
    case VarType::Bool: return "BOOL";
    case VarType::Int: return "INT";
    case VarType::DInt: return "DINT";
    case VarType::Real: return "REAL";
  }
  return "?";
}

const StVar* StProgram::Find(const std::string& name) const {
  for (const auto& v : vars) {
    if (v.name == name) return &v;
  }
  return nullptr;
}

namespace {

enum class Tk {
  End, Ident, Number,
  Program, EndProgram, VarInput, VarOutput, Var, EndVar,
  If, Then, Elsif, Else, EndIf, While, Do, EndWhile,
  And, Or, Not, Min, Max, Now, True, False,
  T_Bool, T_Int, T_DInt, T_Real,
  Assign, Colon, Semi, Comma, LParen, RParen,
  Plus, Minus, Star, Slash,
  Eq, Ne, Lt, Gt, Le, Ge,
};

struct Token {
  Tk kind = Tk::End;
  std::string text;
  double num = 0.0;
  int line = 1;
  int col = 1;
};

std::string Upper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

bool IsKeyword(const std::string& u, Tk* out) {
  if (u == "PROGRAM") { *out = Tk::Program; return true; }
  if (u == "END_PROGRAM") { *out = Tk::EndProgram; return true; }
  if (u == "VAR_INPUT") { *out = Tk::VarInput; return true; }
  if (u == "VAR_OUTPUT") { *out = Tk::VarOutput; return true; }
  if (u == "VAR") { *out = Tk::Var; return true; }
  if (u == "END_VAR") { *out = Tk::EndVar; return true; }
  if (u == "IF") { *out = Tk::If; return true; }
  if (u == "THEN") { *out = Tk::Then; return true; }
  if (u == "ELSIF") { *out = Tk::Elsif; return true; }
  if (u == "ELSE") { *out = Tk::Else; return true; }
  if (u == "END_IF") { *out = Tk::EndIf; return true; }
  if (u == "WHILE") { *out = Tk::While; return true; }
  if (u == "DO") { *out = Tk::Do; return true; }
  if (u == "END_WHILE") { *out = Tk::EndWhile; return true; }
  if (u == "AND") { *out = Tk::And; return true; }
  if (u == "OR") { *out = Tk::Or; return true; }
  if (u == "NOT") { *out = Tk::Not; return true; }
  if (u == "MIN") { *out = Tk::Min; return true; }
  if (u == "MAX") { *out = Tk::Max; return true; }
  if (u == "NOW") { *out = Tk::Now; return true; }
  if (u == "TRUE") { *out = Tk::True; return true; }
  if (u == "FALSE") { *out = Tk::False; return true; }
  if (u == "BOOL") { *out = Tk::T_Bool; return true; }
  if (u == "INT") { *out = Tk::T_Int; return true; }
  if (u == "DINT") { *out = Tk::T_DInt; return true; }
  if (u == "REAL") { *out = Tk::T_Real; return true; }
  return false;
}

struct Lexer {
  const std::string& src;
  std::size_t pos = 0;
  int line = 1;
  int col = 1;
  std::string err;

  explicit Lexer(const std::string& s) : src(s) {}

  char Peek(std::size_t ahead = 0) const {
    return pos + ahead < src.size() ? src[pos + ahead] : '\0';
  }
  void Adv() {
    if (pos >= src.size()) return;
    if (src[pos] == '\n') { ++line; col = 1; }
    else { ++col; }
    ++pos;
  }

  bool Tokenize(std::vector<Token>* out) {
    while (pos < src.size()) {
      const char c = Peek();
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { Adv(); continue; }
      if (c == '/' && Peek(1) == '/') { while (Peek() != '\n' && Peek() != '\0') Adv(); continue; }
      if (c == '(' && Peek(1) == '*') {
        Adv(); Adv();
        while (Peek() != '\0' && !(Peek() == '*' && Peek(1) == ')')) Adv();
        if (Peek() == '\0') { err = "E_LEX: unterminated comment"; return false; }
        Adv(); Adv();
        continue;
      }
      Token t;
      t.line = line; t.col = col;
      if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        std::string id;
        while (std::isalnum(static_cast<unsigned char>(Peek())) || Peek() == '_') {
          id.push_back(Peek()); Adv();
        }
        t.text = Upper(id);
        Tk k;
        t.kind = IsKeyword(t.text, &k) ? k : Tk::Ident;
        out->push_back(t);
        continue;
      }
      if (std::isdigit(static_cast<unsigned char>(c)) ||
          (c == '.' && std::isdigit(static_cast<unsigned char>(Peek(1))))) {
        std::string num;
        while (std::isdigit(static_cast<unsigned char>(Peek())) || Peek() == '.' ||
               Peek() == 'e' || Peek() == 'E' ||
               ((Peek() == '+' || Peek() == '-') && !num.empty() &&
                (num.back() == 'e' || num.back() == 'E'))) {
          num.push_back(Peek()); Adv();
        }
        t.kind = Tk::Number;
        t.text = num;
        t.num = std::strtod(num.c_str(), nullptr);
        out->push_back(t);
        continue;
      }
      auto two = [&](char a, char b, Tk k) -> bool {
        if (Peek() == a && Peek(1) == b) {
          t.kind = k; t.text = std::string{a, b}; Adv(); Adv(); out->push_back(t); return true;
        }
        return false;
      };
      if (two(':', '=', Tk::Assign)) continue;
      if (two('<', '=', Tk::Le)) continue;
      if (two('>', '=', Tk::Ge)) continue;
      if (two('<', '>', Tk::Ne)) continue;
      if (c == ':') { t.kind = Tk::Colon; t.text = ":"; }
      else if (c == ';') { t.kind = Tk::Semi; t.text = ";"; }
      else if (c == ',') { t.kind = Tk::Comma; t.text = ","; }
      else if (c == '(') { t.kind = Tk::LParen; t.text = "("; }
      else if (c == ')') { t.kind = Tk::RParen; t.text = ")"; }
      else if (c == '+') { t.kind = Tk::Plus; t.text = "+"; }
      else if (c == '-') { t.kind = Tk::Minus; t.text = "-"; }
      else if (c == '*') { t.kind = Tk::Star; t.text = "*"; }
      else if (c == '/') { t.kind = Tk::Slash; t.text = "/"; }
      else if (c == '=') { t.kind = Tk::Eq; t.text = "="; }
      else if (c == '<') { t.kind = Tk::Lt; t.text = "<"; }
      else if (c == '>') { t.kind = Tk::Gt; t.text = ">"; }
      else {
        err = "E_LEX: unexpected character '" + std::string(1, c) + "'";
        return false;
      }
      Adv();
      out->push_back(t);
    }
    Token end;
    end.kind = Tk::End;
    end.line = line; end.col = col;
    out->push_back(end);
    return true;
  }
};

struct ExprType {
  VarType type = VarType::Real;
  bool isBool = false;
  bool isNum = true;
};

ExprType NumOf(VarType t) {
  ExprType e;
  e.isBool = false;
  e.isNum = true;
  e.type = t;
  return e;
}
ExprType BoolT() {
  ExprType e;
  e.isBool = true;
  e.isNum = false;
  e.type = VarType::Bool;
  return e;
}

class Parser {
 public:
  Parser(const std::vector<Token>& toks, StProgram* out) : t_(toks), p_(out) {}

  bool Run(std::string* error) {
    if (!ParseProgram()) { *error = err_; return false; }
    return true;
  }

 private:
  const std::vector<Token>& t_;
  std::size_t i_ = 0;
  StProgram* p_ = nullptr;
  std::string err_;
  std::size_t depth_ = 0;

  const Token& Cur() const { return t_[i_]; }
  bool At(Tk k) const { return Cur().kind == k; }
  void Next() { if (i_ + 1 < t_.size()) ++i_; }

  bool Fail(const std::string& code, const std::string& msg) {
    err_ = std::to_string(Cur().line) + ":" + std::to_string(Cur().col) + ": " + code + ": " + msg;
    return false;
  }
  bool Expect(Tk k, const char* what) {
    if (!At(k)) return Fail("E_PARSE", std::string("expected ") + what);
    Next();
    return true;
  }

  bool Emit(Op op, std::uint32_t arg = 0, double imm = 0.0) {
    if (p_->code.size() >= 1024) return Fail("E_TOO_MANY_INSTR", "program exceeds 1024 instructions");
    Instr ins;
    ins.op = op;
    ins.arg = arg;
    ins.imm = imm;
    p_->code.push_back(ins);
    switch (op) {
      case Op::PushConst: case Op::LoadIn: case Op::LoadLocal: case Op::Now: ++depth_; break;
      case Op::StoreOut: case Op::StoreLocal: --depth_; break;
      case Op::Jz: --depth_; break;
      case Op::Dup: ++depth_; break;
      case Op::Trunc: case Op::Round: break;
      case Op::Sel: depth_ -= 2; break;
      case Op::Mux: depth_ -= 4; break;
      default: break;
    }
    if (depth_ > 32) return Fail("E_STACK_OVERFLOW", "expression nesting exceeds stack (32)");
    return true;
  }
  bool Binary(Op op) {
    // 弹出 2、压入 1
    if (depth_ < 2) return Fail("E_STACK_UNDERFLOW", "malformed expression");
    --depth_;
    return Emit(op);
  }

  bool ParseProgram() {
    if (!Expect(Tk::Program, "PROGRAM")) return false;
    if (!At(Tk::Ident)) return Fail("E_PARSE", "expected program name");
    Next();
    for (;;) {
      if (At(Tk::VarInput) || At(Tk::VarOutput) || At(Tk::Var)) {
        if (!ParseVarBlock()) return false;
      } else {
        break;
      }
    }
    while (!At(Tk::EndProgram)) {
      if (At(Tk::End)) return Fail("E_PARSE", "missing END_PROGRAM");
      if (!ParseStmt()) return false;
    }
    Next();
    if (p_->inputCount > 64 || p_->outputCount > 64) {
      return Fail("E_TOO_MANY_IO", "inputs/outputs must be <= 64");
    }
    if (p_->outputCount == 0) {
      return Fail("E_TYPE_MISMATCH", "program needs at least one VAR_OUTPUT");
    }
    return Emit(Op::Halt);
  }

  bool ParseVarBlock() {
    const bool input = At(Tk::VarInput);
    const bool local = At(Tk::Var);
    Next();
    while (!At(Tk::EndVar)) {
      if (!At(Tk::Ident)) return Fail("E_PARSE", "expected variable name");
      const std::string name = Cur().text;
      Next();
      if (!Expect(Tk::Colon, "':'")) return false;
      VarType type;
      switch (Cur().kind) {
        case Tk::T_Bool: type = VarType::Bool; break;
        case Tk::T_Int: type = VarType::Int; break;
        case Tk::T_DInt: type = VarType::DInt; break;
        case Tk::T_Real: type = VarType::Real; break;
        default: return Fail("E_PARSE", "expected type");
      }
      Next();
      if (!Expect(Tk::Semi, "';'")) return false;
      if (p_->Find(name) != nullptr) return Fail("E_DUP_VAR", "duplicate variable " + name);
      StVar v;
      v.name = name;
      v.input = input;
      v.local = local;
      v.type = type;
      v.index = input ? p_->inputCount++ : (local ? p_->localCount++ : p_->outputCount++);
      p_->vars.push_back(v);
    }
    Next();  // END_VAR
    return true;
  }

  bool ParseStmt() {
    const std::size_t base = depth_;
    if (At(Tk::Semi)) { Next(); return true; }
    if (At(Tk::If)) { if (!ParseIf()) return false; return DepthOk(base); }
    if (At(Tk::While)) { if (!ParseWhile()) return false; return DepthOk(base); }
    if (!At(Tk::Ident)) return Fail("E_PARSE", "expected statement");
    const std::string name = Cur().text;
    Next();
    if (!Expect(Tk::Assign, "':='")) return false;
    const StVar* v = p_->Find(name);
    if (v == nullptr) return Fail("E_UNDEFINED_VAR", "unknown variable '" + name + "'");
    if (v->input) return Fail("E_UNSUPPORTED", "cannot assign to VAR_INPUT '" + name + "'");
    ExprType et;
    if (!ParseExpr(&et)) return false;
    if (v->type == VarType::Bool) {
      if (!et.isBool) return Fail("E_TYPE_MISMATCH", "BOOL output needs BOOL expression");
    } else {
      if (et.isBool) return Fail("E_TYPE_MISMATCH", "numeric output needs numeric expression");
      if (v->type != VarType::Real && et.type == VarType::Real) {
        return Fail("E_TYPE_MISMATCH", "REAL cannot be assigned to " + std::string(ToString(v->type)));
      }
    }
    if (!Expect(Tk::Semi, "';'")) return false;
    if (!Emit(v->local ? Op::StoreLocal : Op::StoreOut, v->index)) return false;
    return DepthOk(base);
  }

  bool DepthOk(std::size_t base) {
    if (depth_ != base) return Fail("E_STACK_OVERFLOW", "internal stack imbalance");
    return true;
  }

  bool ParseIf() {
    Next();  // IF
    std::vector<std::size_t> endJumps;
    for (;;) {
      ExprType c;
      if (!ParseExpr(&c)) return false;
      if (!c.isBool) return Fail("E_TYPE_MISMATCH", "IF condition must be BOOL");
      if (!Expect(Tk::Then, "THEN")) return false;
      if (!Emit(Op::Jz, 0)) return false;
      const std::size_t jz = p_->code.size() - 1;

      while (!At(Tk::Elsif) && !At(Tk::Else) && !At(Tk::EndIf)) {
        if (At(Tk::End)) return Fail("E_PARSE", "missing END_IF");
        if (!ParseStmt()) return false;
      }

      if (At(Tk::Elsif) || At(Tk::Else)) {
        if (!Emit(Op::Jmp, 0)) return false;
        endJumps.push_back(p_->code.size() - 1);
        p_->code[jz].arg = static_cast<std::uint32_t>(p_->code.size());
        if (At(Tk::Else)) {
          Next();
          while (!At(Tk::EndIf)) {
            if (At(Tk::End)) return Fail("E_PARSE", "missing END_IF");
            if (!ParseStmt()) return false;
          }
          break;
        }
        Next();  // ELSIF
        continue;
      }
      p_->code[jz].arg = static_cast<std::uint32_t>(p_->code.size());
      break;
    }
    if (!Expect(Tk::EndIf, "END_IF")) return false;
    if (At(Tk::Semi)) Next();
    const std::size_t end = p_->code.size();
    for (std::size_t j : endJumps) p_->code[j].arg = static_cast<std::uint32_t>(end);
    return true;
  }

  bool ParseWhile() {
    Next();  // WHILE
    const std::size_t start = p_->code.size();
    ExprType c;
    if (!ParseExpr(&c)) return false;
    if (!c.isBool) return Fail("E_TYPE_MISMATCH", "WHILE condition must be BOOL");
    if (!Expect(Tk::Do, "DO")) return false;
    if (!Emit(Op::Jz, 0)) return false;
    const std::size_t jz = p_->code.size() - 1;
    while (!At(Tk::EndWhile)) {
      if (At(Tk::End)) return Fail("E_PARSE", "missing END_WHILE");
      if (!ParseStmt()) return false;
    }
    Next();
    if (!Emit(Op::Jmp, static_cast<std::uint32_t>(start))) return false;
    p_->code[jz].arg = static_cast<std::uint32_t>(p_->code.size());
    if (At(Tk::Semi)) Next();
    return true;
  }

  // 表达式
  bool ParseExpr(ExprType* out) { return ParseOr(out); }

  bool ParseOr(ExprType* out) {
    ExprType a;
    if (!ParseAnd(&a)) return false;
    while (At(Tk::Or)) {
      Next();
      ExprType b;
      if (!ParseAnd(&b)) return false;
      if (!a.isBool || !b.isBool) return Fail("E_TYPE_MISMATCH", "OR needs BOOL operands");
      if (!Binary(Op::Max)) return false;
      a = BoolT();
    }
    *out = a;
    return true;
  }

  bool ParseAnd(ExprType* out) {
    ExprType a;
    if (!ParseCmp(&a)) return false;
    while (At(Tk::And)) {
      Next();
      ExprType b;
      if (!ParseCmp(&b)) return false;
      if (!a.isBool || !b.isBool) return Fail("E_TYPE_MISMATCH", "AND needs BOOL operands");
      if (!Binary(Op::Min)) return false;
      a = BoolT();
    }
    *out = a;
    return true;
  }

  bool ParseCmp(ExprType* out) {
    ExprType a;
    if (!ParseAdd(&a)) return false;
    const Tk k = Cur().kind;
    if (k != Tk::Eq && k != Tk::Ne && k != Tk::Lt && k != Tk::Gt && k != Tk::Le && k != Tk::Ge) {
      *out = a;
      return true;
    }
    Next();
    ExprType b;
    if (!ParseAdd(&b)) return false;
    if (a.isBool != b.isBool) return Fail("E_TYPE_MISMATCH", "cannot compare BOOL with numeric");
    switch (k) {
      case Tk::Eq: if (!Binary(Op::CmpEq)) return false; break;
      case Tk::Ne:
        if (!Binary(Op::CmpEq)) return false;
        if (!Emit(Op::PushConst, 0, 0.0)) return false;
        if (!Binary(Op::CmpEq)) return false;
        break;
      case Tk::Lt: if (!Binary(Op::CmpLt)) return false; break;
      case Tk::Gt:
        if (!Emit(Op::Swap)) return false;
        if (!Binary(Op::CmpLt)) return false;
        break;
      case Tk::Le:
        if (!Emit(Op::Swap)) return false;
        if (!Binary(Op::CmpLt)) return false;
        if (!Emit(Op::PushConst, 0, 0.0)) return false;
        if (!Binary(Op::CmpEq)) return false;
        break;
      case Tk::Ge:
        if (!Binary(Op::CmpLt)) return false;
        if (!Emit(Op::PushConst, 0, 0.0)) return false;
        if (!Binary(Op::CmpEq)) return false;
        break;
      default: break;
    }
    *out = BoolT();
    return true;
  }

  bool ParseAdd(ExprType* out) {
    ExprType a;
    if (!ParseMul(&a)) return false;
    while (At(Tk::Plus) || At(Tk::Minus)) {
      const bool plus = At(Tk::Plus);
      Next();
      ExprType b;
      if (!ParseMul(&b)) return false;
      if (!a.isNum || !b.isNum) return Fail("E_TYPE_MISMATCH", "arithmetic needs numeric operands");
      VarType t = (a.type == VarType::Real || b.type == VarType::Real) ? VarType::Real : VarType::Int;
      if (!Binary(plus ? Op::Add : Op::Sub)) return false;
      a = NumOf(t);
    }
    *out = a;
    return true;
  }

  bool ParseMul(ExprType* out) {
    ExprType a;
    if (!ParseUnary(&a)) return false;
    while (At(Tk::Star) || At(Tk::Slash)) {
      const bool mul = At(Tk::Star);
      Next();
      ExprType b;
      if (!ParseUnary(&b)) return false;
      if (!a.isNum || !b.isNum) return Fail("E_TYPE_MISMATCH", "arithmetic needs numeric operands");
      VarType t = (a.type == VarType::Real || b.type == VarType::Real) ? VarType::Real : VarType::Int;
      if (!Binary(mul ? Op::Mul : Op::Div)) return false;
      a = NumOf(t);
    }
    *out = a;
    return true;
  }

  bool ParseUnary(ExprType* out) {
    if (At(Tk::Minus)) {
      Next();
      ExprType a;
      if (!ParseUnary(&a)) return false;
      if (!a.isNum) return Fail("E_TYPE_MISMATCH", "unary minus needs numeric operand");
      if (!Emit(Op::PushConst, 0, 0.0)) return false;
      if (!Emit(Op::Swap)) return false;
      if (!Binary(Op::Sub)) return false;
      *out = a;
      return true;
    }
    if (At(Tk::Not)) {
      Next();
      ExprType a;
      if (!ParseUnary(&a)) return false;
      if (!a.isBool) return Fail("E_TYPE_MISMATCH", "NOT needs BOOL operand");
      if (!Emit(Op::PushConst, 0, 0.0)) return false;
      if (!Binary(Op::CmpEq)) return false;
      *out = BoolT();
      return true;
    }
    return ParsePrimary(out);
  }

  static int BuiltinArity(const std::string& name) {
    const std::string u = Upper(name);
    if (u == "TRUNC" || u == "ROUND" || u == "REAL_TO_INT" || u == "INT_TO_REAL" ||
        u == "BOOL_TO_REAL" || u == "BOOL_TO_INT" || u == "INT_TO_BOOL") return 1;
    if (u == "SEL") return 3;
    if (u == "MUX") return 5;
    return 0;
  }

  bool ParseBuiltin(const std::string& name, ExprType* out) {
    const std::string u = Upper(name);
    if (!Expect(Tk::LParen, "'('")) return false;
    std::vector<ExprType> args;
    for (int i = 0;; ++i) {
      if (i > 0 && !Expect(Tk::Comma, "','")) return false;
      ExprType a;
      if (!ParseExpr(&a)) return false;
      args.push_back(a);
      if (i + 1 >= BuiltinArity(name)) break;
    }
    if (!Expect(Tk::RParen, "')'")) return false;
    if (u == "TRUNC" || u == "ROUND" || u == "REAL_TO_INT") {
      if (!args[0].isNum) return Fail("E_TYPE_MISMATCH", u + " needs numeric arg");
      if (!Emit(u == "ROUND" ? Op::Round : Op::Trunc)) return false;
      *out = NumOf(VarType::Int);
      return true;
    }
    if (u == "INT_TO_REAL") { *out = NumOf(VarType::Real); return true; }
    if (u == "BOOL_TO_REAL") { *out = NumOf(VarType::Real); return true; }
    if (u == "BOOL_TO_INT") { *out = NumOf(VarType::Int); return true; }
    if (u == "INT_TO_BOOL") {
      if (!args[0].isNum) return Fail("E_TYPE_MISMATCH", "INT_TO_BOOL needs numeric arg");
      if (!Emit(Op::PushConst, 0, 0.0)) return false;
      if (!Binary(Op::CmpEq)) return false;
      if (!Emit(Op::PushConst, 0, 0.0)) return false;
      if (!Binary(Op::CmpEq)) return false;
      *out = BoolT();
      return true;
    }
    if (u == "SEL") {
      if (!args[0].isBool) return Fail("E_TYPE_MISMATCH", "SEL G must be BOOL");
      if (!args[1].isNum || !args[2].isNum) return Fail("E_TYPE_MISMATCH", "SEL values must be numeric");
      if (!Emit(Op::Sel)) return false;
      *out = NumOf((args[1].type == VarType::Real || args[2].type == VarType::Real) ? VarType::Real : VarType::Int);
      return true;
    }
    if (u == "MUX") {
      if (!args[0].isNum) return Fail("E_TYPE_MISMATCH", "MUX K must be numeric");
      for (int i = 1; i < 5; ++i) {
        if (!args[i].isNum) return Fail("E_TYPE_MISMATCH", "MUX values must be numeric");
      }
      if (!Emit(Op::Mux)) return false;
      *out = NumOf(VarType::Real);
      return true;
    }
    return Fail("E_PARSE", "unknown function '" + name + "'");
  }

  bool ParsePrimary(ExprType* out) {
    if (At(Tk::True) || At(Tk::False)) {
      const double v = At(Tk::True) ? 1.0 : 0.0;
      Next();
      if (!Emit(Op::PushConst, 0, v)) return false;
      *out = BoolT();
      return true;
    }
    if (At(Tk::Now)) {
      Next();
      if (At(Tk::LParen)) {
        Next();
        if (!Expect(Tk::RParen, "')'")) return false;
      }
      if (!Emit(Op::Now, 0)) return false;
      *out = NumOf(VarType::Int);
      return true;
    }
    if (At(Tk::Number)) {
      const double v = Cur().num;
      const bool real = Cur().text.find('.') != std::string::npos ||
                        Cur().text.find('e') != std::string::npos ||
                        Cur().text.find('E') != std::string::npos;
      Next();
      if (!Emit(Op::PushConst, 0, v)) return false;
      *out = NumOf(real ? VarType::Real : VarType::Int);
      return true;
    }
    if (At(Tk::Ident)) {
      const std::string name = Cur().text;
      Next();
      if (At(Tk::LParen) && BuiltinArity(name) > 0) {
        return ParseBuiltin(name, out);
      }
      const StVar* v = p_->Find(name);
      if (v == nullptr) return Fail("E_UNDEFINED_VAR", "unknown variable '" + name + "'");
      if (v->input) {
        if (!Emit(Op::LoadIn, v->index)) return false;
      } else if (v->local) {
        if (!Emit(Op::LoadLocal, v->index)) return false;
      } else {
        return Fail("E_UNSUPPORTED", "reading VAR_OUTPUT '" + name + "' is not supported in v0");
      }
      *out = (v->type == VarType::Bool) ? BoolT() : NumOf(v->type);
      return true;
    }
    if (At(Tk::LParen)) {
      Next();
      ExprType a;
      if (!ParseExpr(&a)) return false;
      if (!Expect(Tk::RParen, "')'")) return false;
      *out = a;
      return true;
    }
    if (At(Tk::Min) || At(Tk::Max)) {
      const bool isMin = At(Tk::Min);
      Next();
      if (!Expect(Tk::LParen, "'('")) return false;
      ExprType a, b;
      if (!ParseExpr(&a)) return false;
      if (!Expect(Tk::Comma, "','")) return false;
      if (!ParseExpr(&b)) return false;
      if (!Expect(Tk::RParen, "')'")) return false;
      if (!a.isNum || !b.isNum) return Fail("E_TYPE_MISMATCH", "MIN/MAX need numeric args");
      if (!Binary(isMin ? Op::Min : Op::Max)) return false;
      *out = NumOf((a.type == VarType::Real || b.type == VarType::Real) ? VarType::Real : VarType::Int);
      return true;
    }
    return Fail("E_PARSE", "expected expression");
  }
};

}  // namespace

bool CompileSt(const std::string& source, StProgram* out, std::string* error) {
  if (out == nullptr) return false;
  *out = StProgram{};
  std::vector<Token> toks;
  Lexer lx(source);
  if (!lx.Tokenize(&toks)) {
    if (error != nullptr) *error = lx.err;
    return false;
  }
  Parser p(toks, out);
  std::string err;
  if (!p.Run(&err)) {
    if (error != nullptr) *error = err;
    return false;
  }
  return true;
}

}  // namespace stc
}  // namespace ctrl
}  // namespace nexus
