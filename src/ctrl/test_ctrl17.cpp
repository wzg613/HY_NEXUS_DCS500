// M5 第 2 步：程序包（.nsc）与程序仓库（下载/原子替换/回滚）。
#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

std::vector<std::uint8_t> Package(const std::string& src) {
  stc::StProgram p;
  std::string err;
  EXPECT_TRUE(stc::CompileSt(src, &p, &err)) << err;
  std::vector<std::uint8_t> bytes;
  EXPECT_TRUE(stc::SerializeProgram(p, &bytes, &err)) << err;
  return bytes;
}

double ExecOne(Program* vm, double input) {
  IoEntry in[1] = {MakeFloat(1, input, 0)};
  IoEntry out[64];
  std::size_t n = 0;
  if (!vm->Exec(in, 1, out, 64, &n) || n != 1) return 0.0;
  return out[0].value.f;
}

const char* kPlus = "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := a + 1.0;\nEND_PROGRAM\n";
const char* kTimes = "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := a * 2.0;\nEND_PROGRAM\n";

TEST(Ctrl17, PackageRoundTripAndCrc) {
  const auto bytes = Package(kPlus);
  stc::StProgram p;
  std::string err;
  ASSERT_TRUE(stc::ParseProgramPackage(bytes.data(), bytes.size(), &p, &err)) << err;
  EXPECT_EQ(p.inputCount, 1u);
  EXPECT_EQ(p.outputCount, 1u);
  EXPECT_EQ(p.code.back().op, Op::Halt);

  auto bad = bytes;
  bad[stc::kPackageHeaderSize + 3] ^= 0xFF;
  EXPECT_FALSE(stc::ParseProgramPackage(bad.data(), bad.size(), &p, &err));
  EXPECT_NE(err.find("crc"), std::string::npos);

  auto shortPack = bytes;
  shortPack.pop_back();
  EXPECT_FALSE(stc::ParseProgramPackage(shortPack.data(), shortPack.size(), &p, &err));
}

TEST(Ctrl17, LoadActivateAndExecute) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err)) << err;
  std::uint32_t id = 0;
  const auto bytes = Package(kPlus);
  ASSERT_TRUE(store.Load(bytes.data(), bytes.size(), &id, &err)) << err;
  EXPECT_EQ(id, 1u);
  ASSERT_TRUE(store.Activate(id, &err)) << err;
  EXPECT_EQ(store.CurrentId(), 1u);
  ASSERT_NE(store.Current(), nullptr);
  EXPECT_DOUBLE_EQ(ExecOne(store.Current(), 3.0), 4.0);
}

TEST(Ctrl17, HotSwapAndRollback) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  std::uint32_t id1 = 0, id2 = 0;
  const auto b1 = Package(kPlus);
  const auto b2 = Package(kTimes);
  ASSERT_TRUE(store.Load(b1.data(), b1.size(), &id1, &err));
  ASSERT_TRUE(store.Activate(id1, &err));
  ASSERT_TRUE(store.Load(b2.data(), b2.size(), &id2, &err));
  ASSERT_TRUE(store.Activate(id2, &err));
  EXPECT_DOUBLE_EQ(ExecOne(store.Current(), 3.0), 6.0);

  ASSERT_TRUE(store.Rollback(&err)) << err;
  EXPECT_EQ(store.CurrentId(), id1);
  EXPECT_DOUBLE_EQ(ExecOne(store.Current(), 3.0), 4.0);
}

TEST(Ctrl17, RejectsIncompatibleIoCounts) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  std::uint32_t id1 = 0, id2 = 0;
  const auto b1 = Package(kPlus);
  ASSERT_TRUE(store.Load(b1.data(), b1.size(), &id1, &err));
  ASSERT_TRUE(store.Activate(id1, &err));

  const auto b2 = Package(
      "PROGRAM P\nVAR_INPUT a : REAL; b : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\n"
      "y := a + b;\nEND_PROGRAM\n");
  ASSERT_TRUE(store.Load(b2.data(), b2.size(), &id2, &err));
  EXPECT_FALSE(store.Activate(id2, &err));
  EXPECT_NE(err.find("E_INCOMPATIBLE"), std::string::npos);
  EXPECT_EQ(store.CurrentId(), id1);
}

TEST(Ctrl17, SlotRecyclingKeepsCurrentAlive) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  std::vector<std::vector<std::uint8_t>> packs;
  for (int i = 0; i < 5; ++i) packs.push_back(Package(kPlus));
  std::uint32_t last = 0;
  for (std::size_t i = 0; i < packs.size(); ++i) {
    ASSERT_TRUE(store.Load(packs[i].data(), packs[i].size(), &last, &err)) << err;
    ASSERT_TRUE(store.Activate(last, &err)) << err;
  }
  ASSERT_NE(store.Current(), nullptr);
  EXPECT_DOUBLE_EQ(ExecOne(store.Current(), 1.0), 2.0);
  EXPECT_LE(store.List().size(), ProgramStore::kSlots);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
