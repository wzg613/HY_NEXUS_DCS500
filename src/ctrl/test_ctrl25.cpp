#include "program_http.h"
#include "program_store.h"

#include <gtest/gtest.h>

using namespace nexus::ctrl;

TEST(Ctrl25, DebugPauseStepAPI) {
  ProgramStore store;
  ASSERT_TRUE(store.Init(nullptr));
  DebugState dbg;
  ProgramHttpServer srv(&store);
  srv.SetDebugState(&dbg);
  auto rep = srv.Handle("POST", "/ctrl/program/debug", "{\"action\":\"pause\"}", "");
  EXPECT_EQ(rep.status, 200);
  EXPECT_TRUE(dbg.paused.load());
  rep = srv.Handle("POST", "/ctrl/program/debug", "{\"action\":\"step\"}", "");
  EXPECT_EQ(rep.status, 200);
  EXPECT_FALSE(dbg.paused.load());
  EXPECT_TRUE(dbg.step.load());
  rep = srv.Handle("GET", "/ctrl/program/debug", "", "");
  EXPECT_EQ(rep.status, 200);
  EXPECT_NE(rep.body.find("\"paused\""), std::string::npos);
}
