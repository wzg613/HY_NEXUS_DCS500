#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>
#include <cstdlib>

using namespace nexus::ctrl;

TEST(Ctrl26, BreakpointsPersistByProgram) {
  char tmpl[] = "/tmp/nexus-bp-XXXXXX";
  char* dir = mkdtemp(tmpl);
  ASSERT_NE(dir, nullptr);
  stc::StProgram sp;
  sp.code.push_back(Instr{});
  sp.outputCount = 1;
  std::vector<std::uint8_t> bytes;
  std::string err;
  ASSERT_TRUE(stc::SerializeProgram(sp, &bytes, &err)) << err;
  std::uint32_t id = 0;
  {
    ProgramStore st;
    ASSERT_TRUE(st.InitAt(dir, &err)) << err;
    ASSERT_TRUE(st.Load(bytes.data(), bytes.size(), &id, &err)) << err;
    ASSERT_TRUE(st.Activate(id, &err)) << err;
    ASSERT_TRUE(st.Current()->SetBreakpoint(3, true));
    ASSERT_TRUE(st.PersistBreakpoints());
  }
  {
    ProgramStore st;
    ASSERT_TRUE(st.InitAt(dir, &err)) << err;
    ASSERT_NE(st.Current(), nullptr);
    const auto bps = st.Current()->Breakpoints();
    ASSERT_EQ(bps.size(), 1u);
    EXPECT_EQ(bps[0], 3u);
  }
}
