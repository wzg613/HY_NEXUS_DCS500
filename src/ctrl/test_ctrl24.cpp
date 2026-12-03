#include "program_store.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>
#include <cstdlib>

using namespace nexus::ctrl;

TEST(Ctrl24, ForcePersistsAcrossStoreRestart) {
  char tmpl[] = "/tmp/nexus-force-XXXXXX";
  char* dir = mkdtemp(tmpl);
  ASSERT_NE(dir, nullptr);
  stc::StProgram sp;
  sp.code.push_back(Instr{});
  sp.outputCount = 1;
  sp.localCount = 1;
  sp.vars.push_back(stc::StVar{"K", false, true, 0, stc::VarType::Real});
  std::vector<std::uint8_t> bytes;
  std::string err;
  ASSERT_TRUE(stc::SerializeProgram(sp, &bytes, &err)) << err;

  std::uint32_t id = 0;
  {
    ProgramStore st;
    ASSERT_TRUE(st.InitAt(dir, &err)) << err;
    ASSERT_TRUE(st.Load(bytes.data(), bytes.size(), &id, &err)) << err;
    ASSERT_TRUE(st.Activate(id, &err)) << err;
    ASSERT_TRUE(st.Current()->WriteVar("K", 9.0, true));
    ASSERT_TRUE(st.PersistForces());
  }
  {
    ProgramStore st;
    ASSERT_TRUE(st.InitAt(dir, &err)) << err;
    ASSERT_NE(st.Current(), nullptr);
    double v = 0.0; bool forced = false;
    ASSERT_TRUE(st.Current()->VarValue("K", &v, &forced));
    EXPECT_DOUBLE_EQ(v, 9.0);
    EXPECT_TRUE(forced);
  }
}
