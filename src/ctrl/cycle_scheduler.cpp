#include "cycle_scheduler.h"

#include <thread>

namespace nexus {
namespace ctrl {

CycleScheduler::CycleScheduler(std::int64_t cycleMs) {
  if (cycleMs < 1) cycleMs = 1;
  cycleMs_ = cycleMs;
  cycleUs_ = cycleMs * 1000;
  for (auto& bucket : hist_) bucket.store(0, std::memory_order_relaxed);
}

void CycleScheduler::Configure(std::int64_t cycleMs) noexcept {
  if (cycleMs < 1) cycleMs = 1;
  cycleMs_ = cycleMs;
  cycleUs_ = cycleMs * 1000;
  spinMarginUs_ = 0;
  Reset();
}

void CycleScheduler::SetSpinMarginUs(std::int64_t us) noexcept {
  if (us < 0) us = 0;
  if (us > cycleUs_ / 2) us = cycleUs_ / 2;  // 自旋不得超过半周期（否则等于忙等）
  spinMarginUs_ = us;
}

void CycleScheduler::Start(Clock::time_point now) noexcept {
  // 语义：Start 之后**立即**执行首拍（调用方负责），下一次 TickAt 期望落在
  // now + cycle。因此 deadline 指向"下一拍"，而不是"现在"。
  started_ = true;
  deadline_ = now + std::chrono::microseconds(cycleUs_);
}

void CycleScheduler::Reset() noexcept {
  started_ = false;
  deadline_ = Clock::time_point{};
  ticks_ = 0;
  lateTicks_ = 0;
  missedTicks_ = 0;
  skippedCycles_ = 0;
  maxLateUs_ = 0;
  sumLateUs_ = 0;
  for (auto& bucket : hist_) bucket.store(0, std::memory_order_relaxed);
}

void CycleScheduler::RecordLate(std::int64_t lateUs) noexcept {
  if (lateUs < 0) return;
  const std::size_t index = static_cast<std::size_t>(lateUs) < kHistogramBuckets
                                ? static_cast<std::size_t>(lateUs)
                                : kHistogramBuckets - 1;
  hist_[index].fetch_add(1, std::memory_order_relaxed);
}

CycleScheduler::Tick CycleScheduler::TickAt(Clock::time_point now) noexcept {
  Tick tick;
  if (!started_) {
    // 未显式 Start：把当前时刻作为锚点，本次不计周期（等价于 WaitNext 首拍）。
    Start(now);
    tick.first = true;
    return tick;
  }

  // 早醒（理论上 sleep_until 不会，但合成时钟/时钟调整会出现）：
  // 本次算一拍，但 **deadline 不动** —— 否则每早醒一次就把后续节奏提前一截，
  // 形成“负漂移”。下一拍仍等到原 deadline。
  if (now < deadline_) {
    tick.lateUs = 0;
    tick.cycleIndex = ++ticks_;
    return tick;
  }

  const auto late = now - deadline_;
  std::int64_t lateUs =
      std::chrono::duration_cast<std::chrono::microseconds>(late).count();

  tick.lateUs = lateUs;
  tick.cycleIndex = ++ticks_;
  if (lateUs > 0) {
    ++lateTicks_;
    sumLateUs_ += lateUs;
    if (lateUs > maxLateUs_) maxLateUs_ = lateUs;
    RecordLate(lateUs);
  }

  // 锚定推进：deadline = deadline + 1 周期。
  deadline_ += std::chrono::microseconds(cycleUs_);
  if (now > deadline_) {
    // 迟到超过一整拍：跳过整拍并重锚（不补扫）。skipped 至少为 1。
    const auto behind = now - deadline_;
    const auto behindUs =
        std::chrono::duration_cast<std::chrono::microseconds>(behind).count();
    const std::int64_t skipped = behindUs / cycleUs_ + 1;
    deadline_ += std::chrono::microseconds(skipped * cycleUs_);
    tick.skippedCycles = skipped;
    ++missedTicks_;
    skippedCycles_ += static_cast<std::uint64_t>(skipped);
  }
  return tick;
}

bool CycleScheduler::WaitNext() noexcept {
  if (!started_) {
    Start(Clock::now());
    return true;
  }
  if (spinMarginUs_ > 0) {
    const auto spinFrom = deadline_ - std::chrono::microseconds(spinMarginUs_);
    std::this_thread::sleep_until(spinFrom);
    while (Clock::now() < deadline_) {
      std::this_thread::yield();
    }
  } else {
    std::this_thread::sleep_until(deadline_);
  }
  TickAt(Clock::now());
  return true;
}

CycleScheduler::Stats CycleScheduler::GetStats() const noexcept {
  Stats s;
  s.ticks = ticks_;
  s.lateTicks = lateTicks_;
  s.missedTicks = missedTicks_;
  s.skippedCycles = skippedCycles_;
  s.maxLateUs = maxLateUs_;
  s.meanLateUs = lateTicks_ == 0 ? 0 : sumLateUs_ / static_cast<std::int64_t>(lateTicks_);

  // 分位数只统计“迟到拍”（lateUs > 0）；准时拍不进直方图，避免把 0 桶灌满后
  // 分位数恒为 0（那是“平均值掩盖尾部”的另一种写法）。
  if (lateTicks_ == 0) return s;
  auto percentile = [this](double p) -> std::int64_t {
    const double target = static_cast<double>(lateTicks_) * p;
    std::uint64_t cumulative = 0;
    for (std::size_t i = 0; i < kHistogramBuckets; ++i) {
      cumulative += hist_[i].load(std::memory_order_relaxed);
      if (static_cast<double>(cumulative) >= target) return static_cast<std::int64_t>(i);
    }
    return static_cast<std::int64_t>(kHistogramBuckets - 1);
  };
  s.p99LateUs = percentile(0.99);
  s.p999LateUs = percentile(0.999);
  return s;
}

}  // namespace ctrl
}  // namespace nexus
