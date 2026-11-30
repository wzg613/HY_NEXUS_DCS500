// B 方案 M1：Program（静态内存执行体）用例。
//
// 钉住四件事：
//   1. 程序语义正确（栈式指令、输入取值、输出回写、时标透传）；
//   2. 故障确定性：死循环/除零/越界/未定义指令都变成 Fault 码，不挂死、不写 Inf/NaN；
//   3. 执行期零分配；
//   4. 能作为 ScanFn 直接接进 ScanLoop（不是“只测自己”）。

#include "program.h"
#include "scan_loop.h"

#include <gtest/gtest.h>

#include <cstdint>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace nexus {
namespace ctrl {
namespace {

std::vector<Instr> SimpleProgram() {
  return {
      {Op::PushConst, {0, 0, 0}, 0, 2.0},  // 2
      {Op::LoadIn, {0, 0, 0}, 0, 0.0},     // in
      {Op::Mul, {0, 0, 0}, 0, 0.0},        // 2*in
      {Op::PushConst, {0, 0, 0}, 0, 1.0},  // 1
      {Op::Add, {0, 0, 0}, 0, 0.0},        // 2*in+1
      {Op::StoreOut, {0, 0, 0}, 0, 0.0},
      {Op::Halt, {0, 0, 0}, 0, 0.0},
  };
}

TEST(Ctrl04, LoadRejectsInvalid) {
  Program p;
  std::string err;
  Instr good[1] = {{Op::Halt, {0, 0, 0}, 0, 0.0}};
  EXPECT_FALSE(p.Load(nullptr, 1, 1, 1, &err));
  EXPECT_FALSE(p.Load(good, 0, 1, 1, &err));
  EXPECT_FALSE(p.Load(good, 1, 1, 0, &err)) << "输出数为 0 的程序无意义，必须拒绝";
  EXPECT_TRUE(p.Load(good, 1, 1, 1, &err)) << err;
  EXPECT_EQ(p.InstructionCount(), 1u);
}

TEST(Ctrl04, ExecComputesAndPropagatesTimestamp) {
  Program p;
  auto code = SimpleProgram();
  ASSERT_TRUE(p.Load(code.data(), code.size(), 1, 1));

  IoEntry in[1] = {MakeFloat(7, 3.0, 12345)};
  IoEntry out[4];
  std::size_t n = 0;
  ASSERT_TRUE(p.Exec(in, 1, out, 4, &n));
  ASSERT_EQ(n, 1u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 7.0);  // 2*3+1
  EXPECT_EQ(out[0].quality, Quality::Good);
  EXPECT_EQ(out[0].tsMonoMs, 12345);
  EXPECT_EQ(p.LastFault(), Fault::None);
}

TEST(Ctrl04, StepLimitTurnsInfiniteLoopIntoFault) {
  Program p;
  Instr loop[1] = {{Op::Jmp, {0, 0, 0}, 0, 0.0}};  // Jmp 0
  ASSERT_TRUE(p.Load(loop, 1, 1, 1));
  p.SetMaxSteps(100);

  IoEntry in[1] = {MakeFloat(1, 0.0, 1)};
  IoEntry out[1];
  std::size_t n = 0;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::StepLimit);
  EXPECT_EQ(p.LastSteps(), 100u) << "必须在步数上限处停下，而不是挂死";
}

TEST(Ctrl04, DivByZeroIsFaultNotInfinity) {
  Program p;
  Instr code[3] = {{Op::PushConst, {0, 0, 0}, 0, 1.0},
                   {Op::PushConst, {0, 0, 0}, 0, 0.0},
                   {Op::Div, {0, 0, 0}, 0, 0.0}};
  ASSERT_TRUE(p.Load(code, 3, 1, 1));
  IoEntry in[1] = {MakeFloat(1, 0.0, 1)};
  IoEntry out[1] = {MakeFloat(9, 9.0, 9)};
  std::size_t n = 7;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::DivByZero);
  EXPECT_EQ(n, 0u) << "失败时不得留下部分输出";
}

TEST(Ctrl04, StackUnderflowIsFault) {
  Program p;
  Instr code[2] = {{Op::Add, {0, 0, 0}, 0, 0.0}, {Op::Halt, {0, 0, 0}, 0, 0.0}};
  ASSERT_TRUE(p.Load(code, 2, 1, 1));
  IoEntry in[1] = {MakeFloat(1, 1.0, 1)};
  IoEntry out[1];
  std::size_t n = 0;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::StackUnderflow);
}

TEST(Ctrl04, JumpOutOfRangeIsFault) {
  Program p;
  Instr code[1] = {{Op::Jmp, {0, 0, 0}, 999, 0.0}};
  ASSERT_TRUE(p.Load(code, 1, 1, 1));
  IoEntry in[1] = {MakeFloat(1, 1.0, 1)};
  IoEntry out[1];
  std::size_t n = 0;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::BadPc);
}

TEST(Ctrl04, MissingHaltIsFault) {
  Program p;
  Instr code[1] = {{Op::PushConst, {0, 0, 0}, 0, 1.0}};  // 没有 Halt
  ASSERT_TRUE(p.Load(code, 1, 1, 1));
  IoEntry in[1] = {MakeFloat(1, 1.0, 1)};
  IoEntry out[1];
  std::size_t n = 0;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::BadPc);
}

TEST(Ctrl04, StackOverflowIsFault) {
  Program p;
  std::vector<Instr> code;
  for (int i = 0; i < 40; ++i) code.push_back({Op::PushConst, {0, 0, 0}, 0, 1.0});
  code.push_back({Op::Halt, {0, 0, 0}, 0, 0.0});
  ASSERT_TRUE(p.Load(code.data(), code.size(), 1, 1));
  IoEntry in[1] = {MakeFloat(1, 1.0, 1)};
  IoEntry out[1];
  std::size_t n = 0;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::StackOverflow);
}

TEST(Ctrl04, InputIndexOutOfRangeIsFault) {
  Program p;
  Instr code[2] = {{Op::LoadIn, {0, 0, 0}, 3, 0.0}, {Op::Halt, {0, 0, 0}, 0, 0.0}};
  ASSERT_TRUE(p.Load(code, 2, 4, 1));
  IoEntry in[1] = {MakeFloat(1, 1.0, 1)};  // 本拍只来了 1 个输入
  IoEntry out[1];
  std::size_t n = 0;
  EXPECT_FALSE(p.Exec(in, 1, out, 1, &n));
  EXPECT_EQ(p.LastFault(), Fault::InputOutOfRange);
}

TEST(Ctrl04, ExecDoesNotAllocate) {
  Program p;
  auto code = SimpleProgram();
  ASSERT_TRUE(p.Load(code.data(), code.size(), 1, 1));
  IoEntry in[1] = {MakeFloat(1, 2.0, 1)};
  IoEntry out[1];
  std::size_t n = 0;
  for (int i = 0; i < 100; ++i) ASSERT_TRUE(p.Exec(in, 1, out, 1, &n));

#if defined(__GLIBC__)
  struct mallinfo2 before = mallinfo2();
  for (int i = 0; i < 20000; ++i) {
    ASSERT_TRUE(p.Exec(in, 1, out, 1, &n));
  }
  struct mallinfo2 after = mallinfo2();
  const std::int64_t delta = static_cast<std::int64_t>(after.uordblks) -
                             static_cast<std::int64_t>(before.uordblks);
  EXPECT_LE(delta, 0) << "Exec 期间发生堆分配（" << delta << " B）";
#else
  GTEST_SKIP() << "mallinfo2 不可用（非 glibc）";
#endif
}

TEST(Ctrl04, RunsInsideScanLoop) {
  ScanLoop loop;
  ScanLoopConfig cfg;
  cfg.inputCapacity = 4;
  cfg.outputCapacity = 4;
  cfg.cycleMs = 1;
  ASSERT_TRUE(loop.Init(cfg));

  Program p;
  auto code = SimpleProgram();
  ASSERT_TRUE(p.Load(code.data(), code.size(), 1, 1));

  IoEntry in[1] = {MakeFloat(1, 4.0, 99)};
  ASSERT_TRUE(loop.Input().Publish(in, 1, 99));
  loop.RunOnce(Program::ScanThunk, &p);

  IoEntry out[4];
  std::size_t n = 0;
  std::int64_t ts = 0;
  ASSERT_TRUE(loop.Output().Latch(out, 4, &n, &ts));
  ASSERT_EQ(n, 1u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 9.0);  // 2*4+1
  EXPECT_EQ(ts, 99);
  EXPECT_EQ(loop.GetStats().scanFaults, 0u);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
