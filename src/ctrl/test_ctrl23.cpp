#include "program.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>

using namespace nexus::ctrl;

TEST(Ctrl23, V3CarriesVarMetadata) {
  stc::StProgram p;
  p.code.push_back(Instr{});
  p.localCount = 1;
  p.vars.push_back(stc::StVar{"K", false, true, 0, stc::VarType::Real});
  std::vector<std::uint8_t> bytes;
  std::string err;
  ASSERT_TRUE(stc::SerializeProgram(p, &bytes, &err)) << err;
  ASSERT_EQ(bytes[4], 3);
  stc::StProgram q;
  ASSERT_TRUE(stc::ParseProgramPackage(bytes.data(), bytes.size(), &q, &err)) << err;
  ASSERT_EQ(q.vars.size(), 1u);
  EXPECT_EQ(q.vars[0].name, "K");
  EXPECT_TRUE(q.vars[0].local);
}

TEST(Ctrl23, ProgramVarWriteForce) {
  Program pr;
  const Instr code[1] = {Instr{}};
  ASSERT_TRUE(pr.LoadWithLocals(code, 1, 0, 1, 1, nullptr));
  pr.SetVarMeta({VarInfo{"K", 3, 2, 0}});
  double v = 0.0;
  bool forced = false;
  ASSERT_TRUE(pr.WriteVar("K", 7.0, true));
  ASSERT_TRUE(pr.VarValue("K", &v, &forced));
  EXPECT_DOUBLE_EQ(v, 7.0);
  EXPECT_TRUE(forced);
  ASSERT_TRUE(pr.ClearForce("K"));
  ASSERT_TRUE(pr.VarValue("K", &v, &forced));
  EXPECT_FALSE(forced);
}
