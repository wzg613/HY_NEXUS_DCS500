// B 方案 M1：CycleScheduler 契约用例。
//
// 钉住三件事：
//   1. 锚定推进（不累积漂移）；
//   2. 迟到未跨拍 = 只记 late，不跳拍；跨拍 = 跳拍并重锚（不补扫）；
//   3. 早醒不得把 deadline 越推越早。
//
// 除最后一个 RealTimeSmoke 外，全部用合成时刻，不依赖真实睡眠（CI 可复现）。

#include "cycle_scheduler.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <iostream>

namespace nexus {
namespace ctrl {
namespace {

using Clock = CycleScheduler::Clock;
using std::chrono::microseconds;
using std::chrono::milliseconds;

TEST(Ctrl02, CycleMsClamped) {
  CycleScheduler zero(0);
  EXPECT_EQ(zero.CycleMs(), 1);
  CycleScheduler negative(-5);
  EXPECT_EQ(negative.CycleMs(), 1);
  CycleScheduler normal(100);
  EXPECT_EQ(normal.CycleUs(), 100000);
}

TEST(Ctrl02, TickBeforeStartIsReportedAsFirst) {
  CycleScheduler sched(10);
  const auto t0 = Clock::time_point{} + milliseconds(1000);
  const auto tick = sched.TickAt(t0);
  EXPECT_TRUE(tick.first);
  EXPECT_EQ(tick.cycleIndex, 0u);
  EXPECT_TRUE(sched.Started());
  // Start 之后 deadline 指向“下一拍”：t0 + 一个周期。
  EXPECT_EQ(sched.Deadline(), t0 + milliseconds(10));
}

TEST(Ctrl02, OnTimeTicksDoNotDrift) {
  CycleScheduler sched(10);
  const auto t0 = Clock::time_point{} + milliseconds(1000);
  sched.Start(t0);
  for (int i = 1; i <= 1000; ++i) {
    const auto tick = sched.TickAt(t0 + milliseconds(10 * i));
    ASSERT_EQ(tick.lateUs, 0) << "i=" << i;
    ASSERT_EQ(tick.skippedCycles, 0) << "i=" << i;
  }
  const auto stats = sched.GetStats();
  EXPECT_EQ(stats.ticks, 1000u);
  EXPECT_EQ(stats.lateTicks, 0u);
  EXPECT_EQ(stats.skippedCycles, 0u);
  // 1000 拍之后 deadline 必须精确落在 t0 + 1001×周期（锚定，而不是“每拍 now+cycle”）。
  EXPECT_EQ(sched.Deadline(), t0 + milliseconds(10010));
}

TEST(Ctrl02, LateWithinCycleIsRecordedButNotSkipped) {
  CycleScheduler sched(10);
  const auto t0 = Clock::time_point{} + milliseconds(1000);
  sched.Start(t0);

  const auto tick = sched.TickAt(t0 + milliseconds(10) + microseconds(500));
  EXPECT_EQ(tick.lateUs, 500);
  EXPECT_EQ(tick.skippedCycles, 0);
  EXPECT_EQ(sched.Deadline(), t0 + milliseconds(20));

  const auto next = sched.TickAt(t0 + milliseconds(20));
  EXPECT_EQ(next.lateUs, 0) << "迟到 500µs 不应把下一拍也拖晚";
  EXPECT_EQ(sched.GetStats().lateTicks, 1u);
  EXPECT_EQ(sched.GetStats().missedTicks, 0u);
}

TEST(Ctrl02, MissedCycleReanchorsAndCountsSkips) {
  CycleScheduler sched(10);
  const auto t0 = Clock::time_point{} + milliseconds(1000);
  sched.Start(t0);

  // 25 ms 才醒：10 ms 这一拍被迟到执行，20 ms 那一拍整拍错过 ⇒ skip=1，
  // 下一拍重锚到 30 ms（而不是 20 ms 补扫）。
  const auto tick = sched.TickAt(t0 + milliseconds(25));
  EXPECT_EQ(tick.lateUs, 15000);
  EXPECT_EQ(tick.skippedCycles, 1);
  EXPECT_EQ(sched.Deadline(), t0 + milliseconds(30));

  const auto stats = sched.GetStats();
  EXPECT_EQ(stats.missedTicks, 1u);
  EXPECT_EQ(stats.skippedCycles, 1u);

  // 重锚之后回到准时节奏。
  const auto next = sched.TickAt(t0 + milliseconds(30));
  EXPECT_EQ(next.lateUs, 0);
  EXPECT_EQ(next.skippedCycles, 0);
}

TEST(Ctrl02, EarlyWakeDoesNotPushDeadlineEarlier) {
  CycleScheduler sched(10);
  const auto t0 = Clock::time_point{} + milliseconds(1000);
  sched.Start(t0);

  const auto tick = sched.TickAt(t0 + milliseconds(4));  // 早醒 6 ms
  EXPECT_EQ(tick.lateUs, 0) << "早醒必须钳为 0，不能产生负迟到";
  EXPECT_EQ(sched.Deadline(), t0 + milliseconds(10)) << "早醒不得缩短当前周期";
}

TEST(Ctrl02, HistogramPercentiles) {
  CycleScheduler sched(10);
  const auto t0 = Clock::time_point{} + milliseconds(1000);
  sched.Start(t0);
  for (int i = 1; i <= 100; ++i) {
    sched.TickAt(t0 + milliseconds(10 * i) + microseconds(1000));
  }
  const auto stats = sched.GetStats();
  EXPECT_EQ(stats.lateTicks, 100u);
  EXPECT_EQ(stats.maxLateUs, 1000);
  EXPECT_EQ(stats.p99LateUs, 1000);
  EXPECT_EQ(stats.meanLateUs, 1000);
}

TEST(Ctrl02, SpinMarginIsClampedToHalfCycle) {
  CycleScheduler sched(10);
  sched.SetSpinMarginUs(999999);  // 超过半周期
  // 没有 getter：用真实等待验证不挂死即可（半周期 5 ms）。
  const auto begin = Clock::now();
  sched.Start(begin);
  sched.WaitNext();
  const auto elapsed = std::chrono::duration_cast<milliseconds>(Clock::now() - begin).count();
  EXPECT_LT(elapsed, 50) << "自旋上限未生效：WaitNext 阻塞过久";
}

// 真实时间冒烟：只验证“能按周期跑、没有跨拍”，不对抖动下强结论
// （开发机不是 PREEMPT_RT，真实抖动指标必须在目标硬件上测，见设计稿 §11）。
TEST(Ctrl02, RealTimeSmoke) {
  CycleScheduler sched(2);
  sched.SetSpinMarginUs(200);
  sched.WaitNext();  // 首拍：只锚定
  constexpr int kCycles = 25;
  for (int i = 0; i < kCycles; ++i) sched.WaitNext();

  const auto stats = sched.GetStats();
  std::cout << "[ctrl02] cycles=" << stats.ticks << " late=" << stats.lateTicks
            << " missed=" << stats.missedTicks << " maxLateUs=" << stats.maxLateUs
            << " p99LateUs=" << stats.p99LateUs << " p999LateUs=" << stats.p999LateUs
            << std::endl;

  EXPECT_EQ(stats.ticks, static_cast<std::uint64_t>(kCycles));
  EXPECT_LE(stats.missedTicks, 1u) << "开发机上允许 1 次跨拍（CI 抖动），不得更多";
  EXPECT_LT(stats.p99LateUs, 20000) << "P99 迟到超过 20 ms：调度器/环境异常";
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
