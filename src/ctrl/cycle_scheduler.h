#ifndef NEXUS_CTRL_CYCLE_SCHEDULER_H
#define NEXUS_CTRL_CYCLE_SCHEDULER_H

// B 方案（DCS-lite）M1：控制周期调度器。
//
// 语义（与设计稿 §5.2/§5.3 一致）：
//   · **锚定**：nextDeadline = 本次锚点 + N × cycle，不用“本轮结束 + cycle”
//     （后者会把扫描耗时累积成周期漂移；这正是现有采集侧曾修过的 Bug R-18）。
//   · **跳拍不追帧**：迟到超过一个完整周期时，跳过整拍并重锚，绝不“补扫”——
//     补扫会让输出节奏抖动，控制路径宁可丢一拍并留下计数。
//   · **可确定性测试**：TickAt(now) 是纯状态推进，测试用合成时刻覆盖
//     “准时/迟到/跨拍/早醒”四种情况，不依赖真实睡眠。
//
// 时间源：调用方传 std::chrono::steady_clock::time_point（单调钟）。墙钟
// （NTP 阶跃）不得参与周期判定 —— 见设计稿 ADR-09。

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace nexus {
namespace ctrl {

class CycleScheduler {
 public:
  static constexpr std::size_t kHistogramBuckets = 4096;  // 1 µs/桶，末桶溢出

  using Clock = std::chrono::steady_clock;

  explicit CycleScheduler(std::int64_t cycleMs);

  CycleScheduler(const CycleScheduler&) = delete;
  CycleScheduler& operator=(const CycleScheduler&) = delete;

  // 重新配置周期（会 Reset 统计与锚点）。运行期改周期属于组态变更，必须
  // 在周期边界执行；本方法只做状态重置，不保证原子切换。
  void Configure(std::int64_t cycleMs) noexcept;

  std::int64_t CycleMs() const noexcept { return cycleMs_; }
  std::int64_t CycleUs() const noexcept { return cycleUs_; }

  // 唤醒提前量：先睡到 deadline - margin，再自旋到 deadline。
  // 0（默认）= 纯 sleep_until，CPU 友好但抖动大（毫秒级）；
  // 100–500 µs = 用一点 CPU 换低抖动（控制站建议 200 µs，需在目标硬件实测）。
  void SetSpinMarginUs(std::int64_t us) noexcept;

  // 显式锚定（幂等：重复调用会把锚点重置到 now）。
  void Start(Clock::time_point now) noexcept;

  // 测试/诊断：是否已启动、当前 deadline。
  bool Started() const noexcept { return started_; }
  Clock::time_point Deadline() const noexcept { return deadline_; }

  struct Tick {
    bool first = false;            // 启动后的第一次 Tick（不算周期）
    std::int64_t lateUs = 0;       // 晚于 deadline 的微秒数（早醒按 0 记）
    std::int64_t skippedCycles = 0;  // 本次因跨拍而跳过的整周期数（0 = 未跨拍）
    std::uint64_t cycleIndex = 0;  // 从 1 开始
  };

  // 推进一拍：由 WaitNext 在睡眠结束后调用；测试可直接喂合成时刻。
  Tick TickAt(Clock::time_point now) noexcept;

  // 睡到下一个 deadline 再推进一拍；首次调用等价于 Start(now)+返回 true。
  bool WaitNext() noexcept;

  struct Stats {
    std::uint64_t ticks = 0;        // 已推进的周期数（不含首次）
    std::uint64_t lateTicks = 0;    // lateUs > 0 的拍数
    std::uint64_t missedTicks = 0;  // 跨拍（skippedCycles > 0）的拍数
    std::uint64_t skippedCycles = 0;
    std::int64_t maxLateUs = 0;
    std::int64_t meanLateUs = 0;  // 仅统计迟到拍
    std::int64_t p99LateUs = 0;
    std::int64_t p999LateUs = 0;
  };
  Stats GetStats() const noexcept;

  // 直方图（1 µs 桶）；越界值落在最后一桶。用于导出 CSV 做抖动分析。
  std::uint64_t HistogramBucket(std::size_t index) const noexcept {
    return index < kHistogramBuckets ? hist_[index].load(std::memory_order_relaxed) : 0;
  }

  void Reset() noexcept;

 private:
  void RecordLate(std::int64_t lateUs) noexcept;

  std::int64_t cycleMs_ = 100;
  std::int64_t cycleUs_ = 100000;
  std::int64_t spinMarginUs_ = 0;

  bool started_ = false;
  Clock::time_point deadline_{};

  std::uint64_t ticks_ = 0;
  std::uint64_t lateTicks_ = 0;
  std::uint64_t missedTicks_ = 0;
  std::uint64_t skippedCycles_ = 0;
  std::int64_t maxLateUs_ = 0;
  std::int64_t sumLateUs_ = 0;
  std::array<std::atomic<std::uint64_t>, kHistogramBuckets> hist_{};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_CYCLE_SCHEDULER_H
