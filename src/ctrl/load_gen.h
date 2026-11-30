#ifndef NEXUS_CTRL_LOAD_GEN_H
#define NEXUS_CTRL_LOAD_GEN_H

// B 方案（DCS-lite）M2：5000 点负载生成器。
//
// 目的：在没有真实 PROFINET I/O 时，按目标点数与周期给控制站运行时施压，
// 产出**可复现**的执行耗时/周期迟到分布，用来回答“这个配置能不能带 5000 点”。
//
// 它测什么：
//   · I/O 映像的发布/锁存（每周期整帧 memcpy，5000×32B = 160 KB）；
//   · 扫描回调逐点运算（out = in*2+1，模拟“每点都有块逻辑”的最坏线性成本）；
//   · 调度器的周期锚定与迟到（复用 CycleScheduler）。
//
// 它不测什么（不要误读）：
//   · 不测 Program 虚拟机的块求值成本（M1 执行体上限 1024 条指令/64 输出，
//     5000 点 ST 程序会走 M5 的编译产物，不属于本工具）；
//   · 不测真实协议栈/网络抖动（那需要 PROFINET 主站，M4）；
//   · 不产生真实输出（只有内存映像），不能替代 I/O 连续性验证。
//
// 两种模式：
//   inline   单线程：Publish → RunOnce → Latch → WaitNextCycle，I/O 与扫描同优先级；
//   threaded 生产者/消费者线程 + ScanLoop::Run，更接近“I/O 线程另有其人”的形态，
//            但线程调度会引入额外迟到，读数时要把这部分算进去。

#include "io_image.h"
#include "scan_loop.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

struct LoadGenConfig {
  std::size_t points = 5000;
  int cycleMs = 100;
  int durationSec = 60;
  bool threaded = false;
  std::size_t verifyEvery = 50;  // 每 N 拍抽验 3 个点（0 = 不验）
};

struct LoadGenStats {
  std::uint64_t cycles = 0;
  std::uint64_t mismatches = 0;
  std::uint64_t latchFailures = 0;
  std::uint64_t scanFaults = 0;
  std::uint64_t missedCycles = 0;
  std::int64_t maxExecUs = 0;
  std::int64_t p50ExecUs = 0;
  std::int64_t p99ExecUs = 0;
  std::int64_t p999ExecUs = 0;
  std::int64_t maxLateUs = 0;
  std::int64_t p99LateUs = 0;
  std::int64_t p999LateUs = 0;
  double pointsPerSec = 0.0;
  double actualSeconds = 0.0;
};

class LoadGenerator {
 public:
  LoadGenerator() = default;
  LoadGenerator(const LoadGenerator&) = delete;
  LoadGenerator& operator=(const LoadGenerator&) = delete;

  bool Init(const LoadGenConfig& config, std::string* error = nullptr);

  // 按 durationSec 跑，写逐拍 CSV（cycle,exec_us,in_count,out_count）。
  bool Run(const std::string& csvPath, LoadGenStats* stats, std::string* error = nullptr);

  // 固定拍数、不写 CSV：测试/快速验证用。
  bool RunCycles(std::size_t cycles, LoadGenStats* stats);

  static bool ScanAll(const IoEntry* in, std::size_t inCount, IoEntry* out,
                      std::size_t* outCount, void* user);

  std::size_t Points() const noexcept { return cfg_.points; }

 private:
  void FillInput(std::uint64_t cycle);
  bool VerifyOnce(std::uint64_t cycle, const IoEntry* out, std::size_t n);
  void RecordExec(std::int64_t execUs);
  void Summarize(LoadGenStats* stats) const;

  LoadGenConfig cfg_{};
  ScanLoop loop_;
  std::vector<IoEntry> inFrame_;
  std::vector<IoEntry> outBuf_;
  std::vector<IoEntry> lastOut_;
  std::size_t lastOutCount_ = 0;

  static constexpr std::size_t kExecBuckets = 4096;
  std::uint64_t execHist_[kExecBuckets] = {0};
  std::uint64_t cycles_ = 0;
  std::uint64_t mismatches_ = 0;
  std::int64_t maxExecUs_ = 0;
  bool initialised_ = false;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_LOAD_GEN_H
