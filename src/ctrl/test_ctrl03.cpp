// B 方案 M1：ScanLoop 端到端用例。
//
// 钉住四件事：
//   1. 一拍真的走完 WaitNext → Latch → 执行 → Publish；
//   2. 输入缺帧不崩、沿用上一帧且**计数**（静默用旧值是最危险的失效模式）；
//   3. 回调返回 false ⇒ 本拍不提交，计 scanFaults；
//   4. 1000 拍连续运行无 latch 失败、无扫描故障（开发机口径，非 RT 指标）。

#include "scan_loop.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>
#include <vector>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace nexus {
namespace ctrl {
namespace {

struct PassThrough {
  std::uint64_t calls = 0;
  std::uint64_t failAfter = 0;  // >0 时，达到该拍数后返回 false
};

bool PassThroughFn(const IoEntry* in, std::size_t n, IoEntry* out, std::size_t* outN,
                   void* user) {
  auto* state = static_cast<PassThrough*>(user);
  ++state->calls;
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = in[i];
    if (out[i].type == PointType::Float) out[i].value.f += 1000.0;
  }
  *outN = n;
  if (state->failAfter != 0 && state->calls >= state->failAfter) return false;
  return true;
}

TEST(Ctrl03, InitRejectsZeroCapacity) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 0;
  cfg.outputCapacity = 4;
  EXPECT_FALSE(loop.Init(cfg));
  cfg.inputCapacity = 4;
  cfg.outputCapacity = 0;
  EXPECT_FALSE(loop.Init(cfg));
  cfg.outputCapacity = 4;
  EXPECT_TRUE(loop.Init(cfg));
  EXPECT_FALSE(loop.Init(cfg)) << "重复 Init 必须失败（避免清空运行中的映像）";
}

TEST(Ctrl03, MissingInputKeepsLastFrameAndCounts) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 4;
  cfg.outputCapacity = 4;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg));

  PassThrough state;
  // 从未发布输入：两拍都应沿用“空上一帧”，并各计一次 latchFailure。
  ASSERT_TRUE(loop.Run(2, PassThroughFn, &state));
  const auto stats = loop.GetStats();
  EXPECT_EQ(stats.cycles, 2u);
  EXPECT_EQ(stats.latchFailures, 2u);
  EXPECT_EQ(stats.scanFaults, 0u);
  EXPECT_EQ(state.calls, 2u);
}

TEST(Ctrl03, OneCycleLatchScanPublish) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 4;
  cfg.outputCapacity = 4;
  cfg.cycleMs = 5;
  ASSERT_TRUE(loop.Init(cfg));

  IoEntry in[2] = {MakeFloat(1, 42.0, 10), MakeBool(2, true, 10)};
  ASSERT_TRUE(loop.Input().Publish(in, 2, 10));

  PassThrough state;
  ASSERT_TRUE(loop.Run(1, PassThroughFn, &state));

  IoEntry out[4];
  std::size_t n = 0;
  std::int64_t ts = 0;
  ASSERT_TRUE(loop.Output().Latch(out, 4, &n, &ts));
  EXPECT_EQ(n, 2u);
  EXPECT_EQ(ts, 10);
  EXPECT_DOUBLE_EQ(out[0].value.f, 1042.0);
  EXPECT_EQ(out[1].value.i, 1);
  EXPECT_EQ(loop.GetStats().commits, 1u);
}

TEST(Ctrl03, ScanFailureDoesNotCommit) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 4;
  cfg.outputCapacity = 4;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg));

  // 每拍都先补一帧输入，避免输入耗尽影响结论。
  PassThrough state;
  state.failAfter = 1;  // 第一拍就失败
  IoEntry in[1] = {MakeFloat(1, 1.0, 1)};
  ASSERT_TRUE(loop.Input().Publish(in, 1, 1));
  ASSERT_TRUE(loop.Run(3, PassThroughFn, &state));

  const auto stats = loop.GetStats();
  EXPECT_EQ(stats.cycles, 3u);
  EXPECT_EQ(stats.scanFaults, 3u);
  EXPECT_EQ(stats.commits, 0u) << "回调失败时不得提交输出";
}

// 语义保证：1000 拍**确定性**运行，每拍先发布输入、再执行一拍、再取走输出。
// 不启线程 —— 线程调度属于环境，不属于 ScanLoop 的契约（并发冒烟另有用例）。
TEST(Ctrl03, ThousandCyclesWithoutLatchFailure) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 8;
  cfg.outputCapacity = 8;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg));

  PassThrough state;
  constexpr std::uint64_t kCycles = 1000;
  std::uint64_t valueMismatches = 0;
  for (std::uint64_t i = 0; i < kCycles; ++i) {
    IoEntry in[2] = {MakeFloat(1, static_cast<double>(i), static_cast<std::int64_t>(i)),
                     MakeBool(2, (i % 2) != 0, static_cast<std::int64_t>(i))};
    ASSERT_TRUE(loop.Input().Publish(in, 2, static_cast<std::int64_t>(i)));
    loop.RunOnce(PassThroughFn, &state);

    IoEntry out[8];
    std::size_t n = 0;
    std::int64_t ts = 0;
    if (!loop.Output().Latch(out, 8, &n, &ts) || n != 2) {
      ++valueMismatches;
      continue;
    }
    if (out[0].value.f != static_cast<double>(i) + 1000.0 ||
        out[1].value.i != static_cast<std::int64_t>((i % 2) != 0)) {
      ++valueMismatches;
    }
  }

  const auto stats = loop.GetStats();
  std::cout << "[ctrl03] cycles=" << stats.cycles
            << " latchFailures=" << stats.latchFailures
            << " scanFaults=" << stats.scanFaults
            << " commits=" << stats.commits
            << " commitDropped=" << stats.commitDropped
            << " maxExecUs=" << stats.maxExecUs
            << " p99ExecUs=" << stats.p99ExecUs << std::endl;

  EXPECT_EQ(stats.cycles, kCycles);
  EXPECT_EQ(state.calls, kCycles);
  EXPECT_EQ(stats.latchFailures, 0u) << "1000 拍内出现输入缺帧：映像语义有问题";
  EXPECT_EQ(stats.scanFaults, 0u);
  EXPECT_EQ(stats.commits, kCycles);
  EXPECT_EQ(stats.commitDropped, 0u);
  EXPECT_EQ(valueMismatches, 0u) << "输出值/质量与输入不一致";
  EXPECT_LT(stats.maxExecUs, 20000) << "单拍耗时超过 20 ms：环境异常或回调阻塞";
}

// 并发冒烟：模拟 I/O 线程与输出取用线程同时工作。
// **只断言不变量**（拍数/和一致性/不崩），不断言 latchFailures==0 ——
// 那是生产者线程的调度问题，不是 ScanLoop 语义（CI -j4 下实测会被饿出缺帧）。
TEST(Ctrl03, ConcurrentIoThreadsSmoke) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 8;
  cfg.outputCapacity = 8;
  cfg.cycleMs = 1;
  cfg.spinMarginUs = 100;
  ASSERT_TRUE(loop.Init(cfg));

  IoEntry seed[2] = {MakeFloat(1, 0.0, 1), MakeBool(2, false, 1)};
  ASSERT_TRUE(loop.Input().Publish(seed, 2, 1));

  std::atomic<bool> stop{false};
  std::atomic<std::uint64_t> outputsRead{0};

  std::thread producer([&]() {
    std::uint64_t f = 1;
    IoEntry frame[2] = {MakeFloat(1, 1.0, 2), MakeBool(2, true, 2)};
    while (!stop.load(std::memory_order_relaxed)) {
      frame[0].tsMonoMs = static_cast<std::int64_t>(f);
      loop.Input().Publish(frame, 2, static_cast<std::int64_t>(f));
      ++f;
    }
  });
  std::thread consumer([&]() {
    IoEntry buf[8];
    std::size_t n = 0;
    std::int64_t ts = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      if (loop.Output().Latch(buf, 8, &n, &ts)) outputsRead.fetch_add(1);
    }
  });

  PassThrough state;
  constexpr std::uint64_t kCycles = 300;
  ASSERT_TRUE(loop.Run(kCycles, PassThroughFn, &state));

  stop.store(true, std::memory_order_relaxed);
  producer.join();
  consumer.join();

  const auto stats = loop.GetStats();
  std::cout << "[ctrl03-smoke] cycles=" << stats.cycles
            << " latchFailures=" << stats.latchFailures
            << " commits=" << stats.commits
            << " commitDropped=" << stats.commitDropped
            << " maxExecUs=" << stats.maxExecUs << std::endl;
  EXPECT_EQ(stats.cycles, kCycles);
  EXPECT_EQ(state.calls, kCycles);
  EXPECT_EQ(stats.scanFaults, 0u);
  // 每拍要么提交、要么因输出堆积丢弃；不允许“悄悄消失”。
  EXPECT_EQ(stats.commits + stats.commitDropped, kCycles);
  EXPECT_GT(outputsRead.load(), 0u);
  EXPECT_LT(stats.maxExecUs, 20000);
}

TEST(Ctrl03, RunDoesNotAllocate) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 16;
  cfg.outputCapacity = 16;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg));

  PassThrough state;
  // 预热：填满输入槽，之后每拍都从“上一帧”继续（缺帧路径也覆盖）。
  IoEntry in[4] = {MakeFloat(1, 1.0, 1), MakeFloat(2, 2.0, 1), MakeBool(3, true, 1),
                   MakeInt(4, 4, 1)};
  ASSERT_TRUE(loop.Input().Publish(in, 4, 1));
  ASSERT_TRUE(loop.Run(50, PassThroughFn, &state));

#if defined(__GLIBC__)
  struct mallinfo2 before = mallinfo2();
  ASSERT_TRUE(loop.Run(200, PassThroughFn, &state));
  struct mallinfo2 after = mallinfo2();
  const std::int64_t delta = static_cast<std::int64_t>(after.uordblks) -
                             static_cast<std::int64_t>(before.uordblks);
  EXPECT_LE(delta, 0) << "Run 期间发生堆分配（" << delta << " B）";
#else
  GTEST_SKIP() << "mallinfo2 不可用（非 glibc）";
#endif
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
