// B 方案 M2：负载生成器用例。
//
// 钉住三件事：
//   1. 5000 点路径真的按“逐点运算”跑（不是空转），输出值可验证；
//   2. 参数非法必须拒绝（点数/周期），不能靠调用方自觉；
//   3. inline 与 threaded 两种形态都能跑完，计数自洽。

#include "load_gen.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

TEST(Ctrl06, InitRejectsBadConfig) {
  LoadGenerator gen;
  LoadGenConfig cfg;
  cfg.points = 0;
  EXPECT_FALSE(gen.Init(cfg));
  cfg.points = 16;
  cfg.cycleMs = 0;
  EXPECT_FALSE(gen.Init(cfg));
  cfg.cycleMs = 100;
  EXPECT_TRUE(gen.Init(cfg));
}

TEST(Ctrl06, InlineRunProducesVerifiableOutputs) {
  LoadGenerator gen;
  LoadGenConfig cfg;
  cfg.points = 256;
  cfg.cycleMs = 5;
  cfg.durationSec = 1;
  cfg.verifyEvery = 1;  // 每拍都抽验 3 个点
  ASSERT_TRUE(gen.Init(cfg));

  LoadGenStats st;
  ASSERT_TRUE(gen.Run("", &st));
  EXPECT_EQ(st.mismatches, 0u) << "输出值不等于 in*2+1：扫描路径或映像语义有问题";
  EXPECT_GT(st.cycles, 20u);
  EXPECT_EQ(st.scanFaults, 0u);
  EXPECT_LT(st.p999ExecUs, 50000);
}

TEST(Ctrl06, CsvHasPerCycleRows) {
  LoadGenerator gen;
  LoadGenConfig cfg;
  cfg.points = 64;
  cfg.cycleMs = 5;
  cfg.durationSec = 1;
  ASSERT_TRUE(gen.Init(cfg));

  const std::string path = "/tmp/nexus-loadgen-test.csv";
  std::remove(path.c_str());
  LoadGenStats st;
  ASSERT_TRUE(gen.Run(path, &st));
  FILE* fp = std::fopen(path.c_str(), "r");
  ASSERT_NE(fp, nullptr);
  char line[256];
  int rows = -1;  // 去掉表头
  bool header = false;
  while (std::fgets(line, sizeof(line), fp) != nullptr) {
    if (!header) {
      header = std::string(line).rfind("cycle,exec_us", 0) == 0;
      continue;
    }
    ++rows;
  }
  std::fclose(fp);
  EXPECT_TRUE(header);
  EXPECT_GT(rows, 20);
  EXPECT_GE(static_cast<std::uint64_t>(rows), st.cycles - 1)
      << "CSV 行数应覆盖实际的拍数";
}

TEST(Ctrl06, ThreadedModeRunsAndCounts) {
  LoadGenerator gen;
  LoadGenConfig cfg;
  cfg.points = 512;
  cfg.cycleMs = 10;
  cfg.durationSec = 1;
  cfg.threaded = true;
  ASSERT_TRUE(gen.Init(cfg));

  LoadGenStats st;
  ASSERT_TRUE(gen.Run("", &st));
  EXPECT_GT(st.cycles, 20u);
  EXPECT_EQ(st.scanFaults, 0u);
  EXPECT_EQ(st.cycles, static_cast<std::uint64_t>((cfg.durationSec * 1000) / cfg.cycleMs));
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
