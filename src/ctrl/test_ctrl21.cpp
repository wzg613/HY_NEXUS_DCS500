// M5：ProgramStore 落盘持久化——重启/重建实例后恢复槽位与激活状态。
#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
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

const char* kProg1 =
    "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\n"
    "y := a + 1.0;\nEND_PROGRAM\n";
const char* kProg2 =
    "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\n"
    "y := a + 2.0;\nEND_PROGRAM\n";

struct TempDir {
  char path[64];
  TempDir() {
    std::strcpy(path, "/tmp/nexus-store-XXXXXX");
    if (::mkdtemp(path) == nullptr) path[0] = '\0';
  }
  ~TempDir() {
    std::string db = std::string(path) + "/programs.db";
    ::unlink(db.c_str());
    db += ".tmp";
    ::unlink(db.c_str());
    ::rmdir(path);
  }
};

TEST(Ctrl21, PersistsAndRestoresSlots) {
  TempDir dir;
  ASSERT_NE(dir.path[0], '\0') << "mkdtemp failed";
  ProgramStore a;
  std::string err;
  ASSERT_TRUE(a.InitAt(dir.path, &err)) << err;

  std::uint32_t id1 = 0, id2 = 0;
  auto p1 = Pack(kProg1);
  auto p2 = Pack(kProg2);
  ASSERT_TRUE(a.Load(p1.data(), p1.size(), &id1, &err)) << err;
  ASSERT_TRUE(a.Activate(id1, &err)) << err;
  ASSERT_TRUE(a.Load(p2.data(), p2.size(), &id2, &err)) << err;
  ASSERT_TRUE(a.Activate(id2, &err)) << err;
  ASSERT_TRUE(a.Rollback(&err)) << err;
  EXPECT_EQ(a.CurrentId(), id1);
  EXPECT_EQ(a.PreviousId(), id2);

  ProgramStore b;
  ASSERT_TRUE(b.InitAt(dir.path, &err)) << err;
  EXPECT_EQ(b.CurrentId(), id1);
  EXPECT_EQ(b.PreviousId(), id2);
  ASSERT_EQ(b.List().size(), 2u);
  ASSERT_NE(b.Current(), nullptr);
  EXPECT_EQ(b.Current()->OutputCount(), 1u);
  // 恢复后的上一个程序仍可激活
  ASSERT_TRUE(b.Activate(id2, &err)) << err;
  EXPECT_EQ(b.CurrentId(), id2);
}

TEST(Ctrl21, RejectsCorruptState) {
  TempDir dir;
  ASSERT_NE(dir.path[0], '\0') << "mkdtemp failed";
  const std::string db = std::string(dir.path) + "/programs.db";
  FILE* f = std::fopen(db.c_str(), "wb");
  ASSERT_NE(f, nullptr);
  std::fwrite("garbage", 1, 7, f);
  std::fclose(f);
  ProgramStore s;
  std::string err;
  EXPECT_FALSE(s.InitAt(dir.path, &err));
  EXPECT_FALSE(err.empty());
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
