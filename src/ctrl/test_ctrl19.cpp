// M5：热换端到端——ProgramStore 原子替换与 ScanLoop 同跑。
#include "program_store.h"
#include "scan_loop.h"
#include "stc/program_package.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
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

struct Ctx {
  ProgramStore* store = nullptr;
};

bool Thunk(const IoEntry* in, std::size_t n, IoEntry* out, std::size_t* outN, void* user) {
  auto* ctx = static_cast<Ctx*>(user);
  Program* p = ctx->store->Current();
  if (p == nullptr) return false;
  return p->Exec(in, n, out, p->OutputCount(), outN);
}

const char* kPlus = "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := a + 1.0;\nEND_PROGRAM\n";
const char* kTimes = "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := a * 2.0;\nEND_PROGRAM\n";

TEST(Ctrl19, DeterministicSwapKeepsScanCorrect) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  std::uint32_t p1 = 0, p2 = 0;
  const auto b1 = Pack(kPlus);
  const auto b2 = Pack(kTimes);
  ASSERT_TRUE(store.Load(b1.data(), b1.size(), &p1, &err));
  ASSERT_TRUE(store.Load(b2.data(), b2.size(), &p2, &err));
  ASSERT_TRUE(store.Activate(p1, &err));

  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 1;
  cfg.outputCapacity = 1;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg, &err)) << err;
  Ctx ctx{&store};

  bool plus = true;
  for (int i = 0; i < 200; ++i) {
    IoEntry in = MakeFloat(1, i, i);
    ASSERT_TRUE(loop.Input().Publish(&in, 1, i));
    loop.RunOnce(&Thunk, &ctx);

    IoEntry out[4];
    std::size_t n = 0;
    std::int64_t ts = 0;
    ASSERT_TRUE(loop.Output().Latch(out, 4, &n, &ts)) << "cycle " << i;
    ASSERT_EQ(n, 1u);
    const double expect = plus ? (i + 1.0) : (i * 2.0);
    EXPECT_DOUBLE_EQ(out[0].value.f, expect) << "cycle " << i;
    if (i % 40 == 39) {
      ASSERT_TRUE(store.Activate(plus ? p2 : p1, &err)) << err;
      plus = !plus;
    }
  }
  const auto s = loop.GetStats();
  EXPECT_EQ(s.scanFaults, 0u);
  EXPECT_EQ(s.commitDropped, 0u);
}

TEST(Ctrl19, ConcurrentSwapsDoNotFaultScan) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  std::uint32_t p1 = 0, p2 = 0;
  const auto b1 = Pack(kPlus);
  const auto b2 = Pack(kTimes);
  ASSERT_TRUE(store.Load(b1.data(), b1.size(), &p1, &err));
  ASSERT_TRUE(store.Load(b2.data(), b2.size(), &p2, &err));
  ASSERT_TRUE(store.Activate(p1, &err));

  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 1;
  cfg.outputCapacity = 1;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg, &err));
  Ctx ctx{&store};

  std::atomic<bool> stopFeed{false};
  std::thread feeder([&] {
    std::int64_t t = 0;
    while (!stopFeed.load()) {
      IoEntry in = MakeFloat(1, 1.0, t);
      loop.Input().Publish(&in, 1, t);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      ++t;
    }
  });

  // 消费者：模拟 I/O 线程每拍取走输出，避免输出槽被占满。
  std::thread consumer([&] {
    IoEntry out[4];
    while (!stopFeed.load()) {
      std::size_t n = 0;
      std::int64_t ts = 0;
      (void)loop.Output().Latch(out, 4, &n, &ts);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  std::thread runner([&] { loop.Run(2000, &Thunk, &ctx); });

  for (int k = 0; k < 100; ++k) {
    ASSERT_TRUE(store.Activate((k % 2 == 0) ? p2 : p1, &err)) << err;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  runner.join();
  stopFeed.store(true);
  feeder.join();
  consumer.join();

  const auto s = loop.GetStats();
  EXPECT_EQ(s.scanFaults, 0u);
  EXPECT_GT(s.commits, 100u);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
