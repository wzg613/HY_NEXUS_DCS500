// M5：VAR 内部变量（LoadLocal/StoreLocal）与局部变量持久性。
#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

struct Runner {
  stc::StProgram prog;
  Program vm;
  bool ok = false;
  std::string err;

  explicit Runner(const std::string& src) {
    if (!stc::CompileSt(src, &prog, &err)) return;
    ok = vm.LoadWithLocals(prog.code.data(), prog.code.size(), prog.inputCount,
                           prog.outputCount, prog.localCount, &err);
  }

  double Run(double in) {
    IoEntry i[1] = {MakeFloat(1, in, 0)};
    IoEntry out[64];
    std::size_t n = 0;
    if (!vm.Exec(i, 1, out, 64, &n) || n < 1) return -1.0;
    return out[0].value.f;
  }
};

const char* kCounter = R"(
PROGRAM P
VAR_INPUT n : INT; END_VAR
VAR i : INT; s : REAL; END_VAR
VAR_OUTPUT y : REAL; END_VAR
i := 0;
s := 0.0;
WHILE i < n DO
  s := s + 1.0;
  i := i + 1;
END_WHILE;
y := s;
END_PROGRAM
)";

TEST(Ctrl18, WhileWithLocalCounter) {
  Runner r(kCounter);
  ASSERT_TRUE(r.ok) << r.err;
  EXPECT_EQ(r.prog.localCount, 2u);
  EXPECT_DOUBLE_EQ(r.Run(5.0), 5.0);
  EXPECT_DOUBLE_EQ(r.Run(0.0), 0.0);
}

TEST(Ctrl18, LocalsPersistAcrossExec) {
  const char* src = R"(
PROGRAM P
VAR count : INT; END_VAR
VAR_OUTPUT y : REAL; END_VAR
count := count + 1;
y := count;
END_PROGRAM
)";
  Runner r(src);
  ASSERT_TRUE(r.ok) << r.err;
  EXPECT_DOUBLE_EQ(r.Run(0.0), 1.0);
  EXPECT_DOUBLE_EQ(r.Run(0.0), 2.0);
}

TEST(Ctrl18, PackagePreservesLocalCount) {
  stc::StProgram p;
  std::string err;
  ASSERT_TRUE(stc::CompileSt(kCounter, &p, &err)) << err;
  std::vector<std::uint8_t> bytes;
  ASSERT_TRUE(stc::SerializeProgram(p, &bytes, &err)) << err;
  stc::StProgram q;
  ASSERT_TRUE(stc::ParseProgramPackage(bytes.data(), bytes.size(), &q, &err)) << err;
  EXPECT_EQ(q.localCount, p.localCount);
  EXPECT_EQ(q.code.size(), p.code.size());
}

TEST(Ctrl18, StoreLoadsProgramWithLocals) {
  stc::StProgram p;
  std::string err;
  ASSERT_TRUE(stc::CompileSt(kCounter, &p, &err));
  std::vector<std::uint8_t> bytes;
  ASSERT_TRUE(stc::SerializeProgram(p, &bytes, &err));

  ProgramStore store;
  ASSERT_TRUE(store.Init(&err));
  std::uint32_t id = 0;
  ASSERT_TRUE(store.Load(bytes.data(), bytes.size(), &id, &err)) << err;
  ASSERT_TRUE(store.Activate(id, &err)) << err;
  IoEntry in[1] = {MakeFloat(1, 3, 0)};
  IoEntry out[64];
  std::size_t n = 0;
  ASSERT_TRUE(store.Current()->Exec(in, 1, out, 64, &n));
  ASSERT_EQ(n, 1u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 3.0);
}

TEST(Ctrl18, RejectsRealToIntLocalNarrowing) {
  stc::StProgram p;
  std::string err;
  EXPECT_FALSE(stc::CompileSt(
      "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR i : INT; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\n"
      "i := a;\ny := 0.0;\nEND_PROGRAM\n",
      &p, &err));
  EXPECT_NE(err.find("E_TYPE_MISMATCH"), std::string::npos);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
