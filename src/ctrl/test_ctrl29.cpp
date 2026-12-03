#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>
#include <cstdlib>

using namespace nexus::ctrl;

TEST(Ctrl29, TaskProgramsPersist) {
  char tmpl[] = "/tmp/nexus-tpg-XXXXXX";
  char* dir = mkdtemp(tmpl);
  ASSERT_NE(dir, nullptr);
  stc::StProgram sp;
  sp.code.push_back(Instr{});
  sp.outputCount = 1;
  std::vector<std::uint8_t> bytes;
  std::string err;
  ASSERT_TRUE(stc::SerializeProgram(sp, &bytes, &err)) << err;
  {
    ProgramStore st;
    ASSERT_TRUE(st.InitAt(dir, &err)) << err;
    ASSERT_TRUE(st.LoadTaskProgram("t1", bytes.data(), bytes.size(), &err)) << err;
    ASSERT_TRUE(st.SetTaskBindings("t1", {}, {"AO0"}, &err)) << err;
  }
  {
    ProgramStore st;
    ASSERT_TRUE(st.InitAt(dir, &err)) << err;
    auto p = st.TaskProgram("t1");
    ASSERT_NE(p, nullptr);
    std::vector<std::string> ins, outs;
    ASSERT_TRUE(st.TaskBindings("t1", &ins, &outs));
    ASSERT_EQ(outs.size(), 1u);
    EXPECT_EQ(outs[0], "AO0");
  }
}
