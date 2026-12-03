#include "task_runtime.h"

#include <gtest/gtest.h>

using namespace nexus::ctrl;

TEST(Ctrl30, FaultTaskExcludedAndReset) {
  TaskRuntime rt;
  ASSERT_TRUE(rt.AddTask({"a", "A", 50, 10, 0, true}));
  ASSERT_TRUE(rt.FaultTask("a", "program fault"));
  const TaskInfo* t = rt.Find("a");
  ASSERT_NE(t, nullptr);
  EXPECT_TRUE(t->fault);
  EXPECT_EQ(t->lastError, "program fault");
  EXPECT_TRUE(rt.Due(1000).empty());
  ASSERT_TRUE(rt.ResetFault("a", 1000));
  EXPECT_FALSE(rt.Find("a")->fault);
  EXPECT_EQ(rt.Due(1000).size(), 1u);
}
