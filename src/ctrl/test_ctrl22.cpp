// M5：程序点位绑定 + 执行映射。
#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

std::vector<std::uint8_t> Pack(const char* src) {
  stc::StProgram p;
  std::string err;
  EXPECT_TRUE(stc::CompileSt(src, &p, &err)) << err;
  std::vector<std::uint8_t> bytes;
  EXPECT_TRUE(stc::SerializeProgram(p, &bytes, &err)) << err;
  return bytes;
}

TEST(Ctrl22, BindingsAndExec) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.InitAt("", &err)) << err;
  auto pkg = Pack(
      "PROGRAM P\nVAR_INPUT x : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\n"
      "y := x + 1.0;\nEND_PROGRAM\n");
  std::uint32_t id = 0;
  ASSERT_TRUE(store.Load(pkg.data(), pkg.size(), &id, &err)) << err;
  ASSERT_TRUE(store.SetBindings(id, {"AI0"}, {"AO0"}, &err)) << err;
  std::vector<std::string> ins, outs;
  ASSERT_TRUE(store.Bindings(id, &ins, &outs));
  ASSERT_EQ(ins.size(), 1u);
  ASSERT_EQ(outs.size(), 1u);
  EXPECT_EQ(ins[0], "AI0");
  EXPECT_EQ(outs[0], "AO0");

  // 绑定数量不符必须拒绝
  EXPECT_FALSE(store.SetBindings(id, {}, {}, &err));

  ASSERT_TRUE(store.Activate(id, &err)) << err;
  IoEntry in[1] = {MakeFloat(1, 41.0, 0)};
  IoEntry out[4]{};
  std::size_t n = 0;
  ASSERT_NE(store.Current(), nullptr);
  ASSERT_TRUE(store.Current()->Exec(in, 1, out, 4, &n));
  ASSERT_EQ(n, 1u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 42.0);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
