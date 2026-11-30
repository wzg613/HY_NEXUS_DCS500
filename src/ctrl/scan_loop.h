#ifndef NEXUS_CTRL_SCAN_LOOP_H
#define NEXUS_CTRL_SCAN_LOOP_H

// B 方案（DCS-lite）M1：扫描循环接线。
//
// 一拍的结构（与设计稿 §4.5 / §5.1 一致）：
//
//   WaitNext（周期锚定）
//     → Latch 输入映像（完整一帧；失败则沿用上一帧并计数）
//     → 执行用户扫描函数（**不得分配、不得阻塞**）
//     → Publish 输出映像（I/O 主站线程按自己的节拍取走）
//
// 三条边界：
//   1. 循环自身零分配：输入/输出暂存、上一帧备份全部在 Init 里分配；
//   2. 输入缺帧不崩：Latch 失败时用上一帧继续（控制站宁可跑旧值也不停扫），
//      但必须计数 —— “静默用旧值”是这类系统最危险的失效模式；
//   3. 扫描函数返回 false = 本拍不提交输出（I/O 侧保持上一帧），计 scanFaults。
//      安全态策略（hold/zero/substitute）属于 M1 第二片，不在本文件里猜。

#include "cycle_scheduler.h"
#include "io_image.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

// 扫描回调：纯函数式，禁止分配/阻塞/抛异常。
//   inputs/inCount   本拍输入快照（可能等于上一帧，见 latchFailures）
//   outputs/outCount 输出缓冲（容量 = config.outputCapacity）；回调写 *outCount
//   返回 false ⇒ 本拍不提交输出
using ScanFn = bool (*)(const IoEntry* inputs, std::size_t inCount, IoEntry* outputs,
                        std::size_t* outCount, void* user);

struct ScanLoopConfig {
  std::size_t inputCapacity = 0;
  std::size_t outputCapacity = 0;
  std::int64_t cycleMs = 100;
  std::int64_t spinMarginUs = 0;  // 见 CycleScheduler::SetSpinMarginUs
};

struct ScanLoopStats {
  std::uint64_t cycles = 0;         // 完成的扫描拍
  std::uint64_t latchFailures = 0;  // 输入缺帧、沿用上一帧的拍数
  std::uint64_t scanFaults = 0;     // 回调返回 false 的拍数
  std::uint64_t commits = 0;        // 成功提交的输出帧
  std::uint64_t commitDropped = 0;  // 输出映像无空闲槽（I/O 侧未取走）
  std::int64_t maxExecUs = 0;       // 单拍“锁存+执行+提交”的最长耗时
  std::int64_t p99ExecUs = 0;
};

class ScanLoop {
 public:
  ScanLoop() = default;
  ScanLoop(const ScanLoop&) = delete;
  ScanLoop& operator=(const ScanLoop&) = delete;

  bool Init(const ScanLoopConfig& config, std::string* error = nullptr);

  // 等待下一个周期边界（首次调用只锚定、立即返回）。供“单线程 inline” bench
  // 或外部驱动使用；与 Run 共用同一个 CycleScheduler。
  bool WaitNextCycle() noexcept;

  // 执行恰好一拍（不睡眠、不推进周期）：供外部调度器或确定性测试使用。
  // 与 Run 共用同一套锁存/提交/计数逻辑，避免“测试路径与生产路径不一致”。
  void RunOnce(ScanFn fn, void* user);

  // 运行 maxCycles 拍（首拍立即执行，之后按周期锚定）。
  // 返回 false 仅表示未 Init 或被 RequestStop 中止；单拍异常只计数不返回失败。
  bool Run(std::uint64_t maxCycles, ScanFn fn, void* user);

  // 跨线程停止（I/O 线程/信号处理可调用）。当前拍的扫描不会被中断。
  void RequestStop() noexcept { stop_.store(true, std::memory_order_relaxed); }

  // 供 I/O 主站线程使用：写输入、取输出（各自单写者/单读者契约）。
  IoImage& Input() noexcept { return input_; }
  IoImage& Output() noexcept { return output_; }

  ScanLoopStats GetStats() const noexcept;

  // 执行耗时直方图（1 µs 桶，末桶溢出）。bench/诊断用，运行期零开销。
  static constexpr std::size_t kExecBuckets = 4096;
  std::uint64_t ExecHistogramBucket(std::size_t index) const noexcept {
    return index < kExecBuckets ? execHist_[index].load(std::memory_order_relaxed) : 0;
  }
  const CycleScheduler& Scheduler() const noexcept { return scheduler_; }

 private:
  void RunOneCycle(ScanFn fn, void* user);

  IoImage input_;
  IoImage output_;
  CycleScheduler scheduler_{100};

  std::size_t inputCapacity_ = 0;
  std::size_t outputCapacity_ = 0;

  std::vector<IoEntry> inputScratch_;  // 本拍 Latch 的落点
  std::vector<IoEntry> lastInputs_;    // 上一帧备份（缺帧时继续用）
  std::vector<IoEntry> outputScratch_; // 回调写这里，成功再 Publish

  std::size_t lastInputCount_ = 0;
  bool initialised_ = false;

  std::atomic<bool> stop_{false};
  std::atomic<std::uint64_t> cycles_{0};
  std::atomic<std::uint64_t> latchFailures_{0};
  std::atomic<std::uint64_t> scanFaults_{0};
  std::atomic<std::uint64_t> commits_{0};
  std::atomic<std::uint64_t> commitDropped_{0};
  std::atomic<std::int64_t> maxExecUs_{0};
  // 执行耗时直方图（1 µs 桶，末桶溢出）；只用于 P99，不做平均。
  std::array<std::atomic<std::uint64_t>, kExecBuckets> execHist_{};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_SCAN_LOOP_H
