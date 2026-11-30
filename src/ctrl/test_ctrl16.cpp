// M5 第 1 步：ST 子集编译器用例（编译 + 在 Program VM 上执行）。
#include "stc/st_compiler.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace stc {
namespace {

struct RunResult {
  bool ok = false;
  std::vector<double> out;
  Fault fault = Fault::None;
  std::uint64_t steps = 0;
};

RunResult CompileAndRun(const std::string& src, const std::vector<double>& inputs) {
  RunResult r;
  StProgram prog;
  std::string err;
  if (!CompileSt(src, &prog, &err)) {
    std::fprintf(stderr, "compile error: %s\n", err.c_str());
    return r;
  }
  Program vm;
  std::string lerr;
  if (!vm.Load(prog.code.data(), prog.code.size(), prog.inputCount, prog.outputCount, &lerr)) {
    std::fprintf(stderr, "load error: %s\n", lerr.c_str());
    return r;
  }
  std::vector<IoEntry> in(prog.inputCount);
  for (std::size_t i = 0; i < in.size(); ++i) {
    in[i] = MakeFloat(static_cast<std::uint32_t>(i + 1), i < inputs.size() ? inputs[i] : 0.0, 0);
  }
  IoEntry out[64];
  std::size_t n = 0;
  r.ok = vm.Exec(in.data(), in.size(), out, 64, &n);
  r.fault = vm.LastFault();
  r.steps = vm.LastSteps();
  for (std::size_t i = 0; i < n; ++i) r.out.push_back(out[i].value.f);
  return r;
}

const char* kArith = R"(
PROGRAM P
VAR_INPUT a : REAL; b : REAL; END_VAR
VAR_OUTPUT y : REAL; END_VAR
y := (a + b) * 2.0 - 1.0;
END_PROGRAM
)";

TEST(Ctrl16, ArithmeticAndPrecedence) {
  const auto r = CompileAndRun(kArith, {3.0, 4.0});
  ASSERT_TRUE(r.ok);
  ASSERT_EQ(r.out.size(), 1u);
  EXPECT_DOUBLE_EQ(r.out[0], 13.0);
}

TEST(Ctrl16, IfElsifElse) {
  const char* src = R"(
PROGRAM P
VAR_INPUT a : REAL; END_VAR
VAR_OUTPUT y : REAL; END_VAR
IF a > 10.0 THEN
  y := 1.0;
ELSIF a > 5.0 THEN
  y := 2.0;
ELSE
  y := 3.0;
END_IF;
END_PROGRAM
)";
  EXPECT_DOUBLE_EQ(CompileAndRun(src, {7.0}).out.at(0), 2.0);
  EXPECT_DOUBLE_EQ(CompileAndRun(src, {11.0}).out.at(0), 1.0);
  EXPECT_DOUBLE_EQ(CompileAndRun(src, {1.0}).out.at(0), 3.0);
}

TEST(Ctrl16, ComparisonsWithSwap) {
  const char* src = R"(
PROGRAM P
VAR_INPUT a : REAL; b : REAL; END_VAR
VAR_OUTPUT le : BOOL; ge : BOOL; ne : BOOL; END_VAR
le := a <= b;
ge := a >= b;
ne := a <> b;
END_PROGRAM
)";
  auto r = CompileAndRun(src, {2.0, 3.0});
  ASSERT_TRUE(r.ok);
  EXPECT_DOUBLE_EQ(r.out[0], 1.0);
  EXPECT_DOUBLE_EQ(r.out[1], 0.0);
  EXPECT_DOUBLE_EQ(r.out[2], 1.0);

  r = CompileAndRun(src, {3.0, 3.0});
  ASSERT_TRUE(r.ok);
  EXPECT_DOUBLE_EQ(r.out[0], 1.0);
  EXPECT_DOUBLE_EQ(r.out[1], 1.0);
  EXPECT_DOUBLE_EQ(r.out[2], 0.0);
}

TEST(Ctrl16, BooleanLogic) {
  const char* src = R"(
PROGRAM P
VAR_INPUT a : REAL; b : REAL; END_VAR
VAR_OUTPUT ok : BOOL; END_VAR
ok := (a > 0.0) AND NOT (b > 0.0);
END_PROGRAM
)";
  EXPECT_DOUBLE_EQ(CompileAndRun(src, {1.0, 0.0}).out.at(0), 1.0);
  EXPECT_DOUBLE_EQ(CompileAndRun(src, {1.0, 1.0}).out.at(0), 0.0);
  EXPECT_DOUBLE_EQ(CompileAndRun(src, {0.0, 0.0}).out.at(0), 0.0);
}

TEST(Ctrl16, MinMaxFunctions) {
  const char* src = R"(
PROGRAM P
VAR_INPUT a : REAL; b : REAL; END_VAR
VAR_OUTPUT lo : REAL; hi : REAL; END_VAR
lo := MIN(a, b);
hi := MAX(a, b);
END_PROGRAM
)";
  const auto r = CompileAndRun(src, {7.0, 2.0});
  ASSERT_TRUE(r.ok);
  EXPECT_DOUBLE_EQ(r.out[0], 2.0);
  EXPECT_DOUBLE_EQ(r.out[1], 7.0);
}

TEST(Ctrl16, InfiniteWhileHitsStepLimit) {
  const char* src = R"(
PROGRAM P
VAR_OUTPUT y : REAL; END_VAR
WHILE 1.0 = 1.0 DO
  y := 1.0;
END_WHILE;
END_PROGRAM
)";
  const auto r = CompileAndRun(src, {});
  EXPECT_FALSE(r.ok);
  EXPECT_EQ(r.fault, Fault::StepLimit);
}

TEST(Ctrl16, ReportsUndefinedVariableWithPosition) {
  StProgram p;
  std::string err;
  EXPECT_FALSE(CompileSt("PROGRAM P\nVAR_OUTPUT y : REAL; END_VAR\ny := x;\nEND_PROGRAM\n", &p, &err));
  EXPECT_NE(err.find("E_UNDEFINED_VAR"), std::string::npos);
  EXPECT_NE(err.find("3:"), std::string::npos);
}

TEST(Ctrl16, RejectsRealToIntNarrowing) {
  StProgram p;
  std::string err;
  EXPECT_FALSE(CompileSt(
      "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : INT; END_VAR\ny := a;\nEND_PROGRAM\n",
      &p, &err));
  EXPECT_NE(err.find("E_TYPE_MISMATCH"), std::string::npos);
}

TEST(Ctrl16, RejectsDuplicateAndInputAssignment) {
  StProgram p;
  std::string err;
  EXPECT_FALSE(CompileSt(
      "PROGRAM P\nVAR_INPUT a : REAL; a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := 0.0;\nEND_PROGRAM\n",
      &p, &err));
  EXPECT_NE(err.find("E_DUP_VAR"), std::string::npos);

  EXPECT_FALSE(CompileSt(
      "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\na := 1.0;\nEND_PROGRAM\n",
      &p, &err));
  EXPECT_NE(err.find("E_UNSUPPORTED"), std::string::npos);
}

TEST(Ctrl16, SelAndTruncBuiltins) {
  StProgram p;
  std::string err;
  ASSERT_TRUE(CompileSt(
      "PROGRAM P\n"
      "VAR_INPUT g : BOOL; a : REAL; b : REAL; END_VAR\n"
      "VAR_OUTPUT y : REAL; t : REAL; END_VAR\n"
      "y := SEL(g, a, b);\n"
      "t := TRUNC(a);\n"
      "END_PROGRAM\n",
      &p, &err))
      << err;
  Program vm;
  ASSERT_TRUE(vm.LoadWithLocals(p.code.data(), p.code.size(), p.inputCount, p.outputCount,
                                p.localCount, &err))
      << err;
  IoEntry in[3] = {MakeFloat(1, 0.0, 0), MakeFloat(2, 10.0, 0), MakeFloat(3, 20.0, 0)};
  IoEntry out[8]{};
  std::size_t n = 0;
  in[0] = MakeFloat(1, 1.0, 0);
  ASSERT_TRUE(vm.Exec(in, 3, out, 8, &n));
  ASSERT_EQ(n, 2u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 20.0);
  EXPECT_DOUBLE_EQ(out[1].value.f, 10.0);
}

TEST(Ctrl16, NowBuiltinRuns) {
  StProgram p;
  std::string err;
  ASSERT_TRUE(CompileSt(
      "PROGRAM P\nVAR_OUTPUT y : REAL; END_VAR\ny := NOW();\nEND_PROGRAM\n", &p, &err))
      << err;
  Program vm;
  ASSERT_TRUE(vm.LoadWithLocals(p.code.data(), p.code.size(), p.inputCount, p.outputCount,
                                p.localCount, &err))
      << err;
  IoEntry in[1]{};
  IoEntry out[8]{};
  std::size_t n = 0;
  ASSERT_TRUE(vm.Exec(in, 0, out, 8, &n));
  ASSERT_EQ(n, 1u);
  EXPECT_GT(out[0].value.f, 0.0);
}

}  // namespace
}  // namespace stc
}  // namespace ctrl
}  // namespace nexus
