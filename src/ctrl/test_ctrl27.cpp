#include "task_runtime.h"

#include <gtest/gtest.h>

using namespace nexus::ctrl;

TEST(Ctrl27, SchedulePriorityAndPeriod) {
  TaskRuntime rt;
  TaskConfig a{"a", "A", 50, 20, 0, true};
  TaskConfig b{"b", "B", 100, 10, 0, true};
  ASSERT_TRUE(rt.AddTask(a));
  ASSERT_TRUE(rt.AddTask(b));
  auto due = rt.Due(1000);
  ASSERT_EQ(due.size(), 2u);
  EXPECT_EQ(due[0], "b");  // 高优先级先
  ASSERT_TRUE(rt.Complete("a", 1000, 5));
  ASSERT_TRUE(rt.Complete("b", 1000, 5));
  EXPECT_EQ(rt.Find("a")->nextDueMs, 1050u);
  EXPECT_TRUE(rt.Due(1020).empty());
  EXPECT_EQ(rt.Due(1050).size(), 1u);
}

TEST(Ctrl27, PauseAndWatchdog) {
  TaskRuntime rt;
  ASSERT_TRUE(rt.AddTask({"a", "A", 50, 10, 20, true}));
  ASSERT_TRUE(rt.SetPaused("a", true));
  EXPECT_TRUE(rt.Due(1000).empty());
  ASSERT_TRUE(rt.SetPaused("a", false));
  ASSERT_FALSE(rt.Complete("a", 1000, 25));
  EXPECT_TRUE(rt.Find("a")->fault);
  EXPECT_TRUE(rt.Due(2000).empty());
  ASSERT_TRUE(rt.ResetFault("a", 2000));
  EXPECT_EQ(rt.Due(2000).size(), 1u);
}
