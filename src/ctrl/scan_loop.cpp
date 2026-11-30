#include "scan_loop.h"

#include <chrono>
#include <cstring>

namespace nexus {
namespace ctrl {

bool ScanLoop::Init(const ScanLoopConfig& config, std::string* error) {
  if (config.inputCapacity == 0 || config.outputCapacity == 0) {
    if (error != nullptr) *error = "scan loop capacities must be > 0";
    return false;
  }
  if (initialised_) {
    if (error != nullptr) *error = "scan loop already initialised";
    return false;
  }
  if (!input_.Init(config.inputCapacity, error)) return false;
  if (!output_.Init(config.outputCapacity, error)) return false;

  inputCapacity_ = config.inputCapacity;
  outputCapacity_ = config.outputCapacity;

  // 全部缓冲在 Init 分配；RunOneCycle 只做 memcpy 与原子操作。
  inputScratch_.resize(inputCapacity_);
  lastInputs_.resize(inputCapacity_);
  outputScratch_.resize(outputCapacity_);
  lastInputCount_ = 0;

  scheduler_.Configure(config.cycleMs);
  scheduler_.SetSpinMarginUs(config.spinMarginUs);
  for (auto& bucket : execHist_) bucket.store(0, std::memory_order_relaxed);

  initialised_ = true;
  return true;
}

void ScanLoop::RunOneCycle(ScanFn fn, void* user) {
  const auto cycleStart = CycleScheduler::Clock::now();

  std::size_t inCount = 0;
  std::int64_t ts = 0;
  if (input_.Latch(inputScratch_.data(), inputCapacity_, &inCount, &ts)) {
    if (inCount > 0) {
      std::memcpy(lastInputs_.data(), inputScratch_.data(), inCount * sizeof(IoEntry));
    }
    lastInputCount_ = inCount;
  } else {
    // 缺帧：沿用上一帧继续扫描。这是控制站的“降级但不停机”选择，必须可观测。
    latchFailures_.fetch_add(1, std::memory_order_relaxed);
    inCount = lastInputCount_;
  }
  if (inCount > inputCapacity_) inCount = inputCapacity_;  // 防御：绝不给回调越界

  std::size_t outCount = 0;
  const bool ok = fn(lastInputs_.data(), inCount, outputScratch_.data(), &outCount, user);

  if (!ok) {
    // 回调声明本拍输出不可信：不提交（I/O 侧保持上一帧），计数。
    scanFaults_.fetch_add(1, std::memory_order_relaxed);
  } else if (outCount > outputCapacity_) {
    // 回调违约（写超容量）：拒绝提交而不是截断，按故障计数。
    scanFaults_.fetch_add(1, std::memory_order_relaxed);
  } else if (output_.Publish(outputScratch_.data(), outCount, ts)) {
    commits_.fetch_add(1, std::memory_order_relaxed);
  } else {
    commitDropped_.fetch_add(1, std::memory_order_relaxed);
  }

  const auto execUs = std::chrono::duration_cast<std::chrono::microseconds>(
                          CycleScheduler::Clock::now() - cycleStart)
                          .count();
  if (execUs > maxExecUs_.load(std::memory_order_relaxed)) {
    maxExecUs_.store(execUs, std::memory_order_relaxed);
  }
  const std::size_t bucket = static_cast<std::size_t>(execUs) < kExecBuckets
                                 ? static_cast<std::size_t>(execUs)
                                 : kExecBuckets - 1;
  execHist_[bucket].fetch_add(1, std::memory_order_relaxed);

  cycles_.fetch_add(1, std::memory_order_relaxed);
}

bool ScanLoop::WaitNextCycle() noexcept {
  if (!initialised_) return false;
  return scheduler_.WaitNext();
}

void ScanLoop::RunOnce(ScanFn fn, void* user) {
  if (!initialised_ || fn == nullptr) return;
  RunOneCycle(fn, user);
}

bool ScanLoop::Run(std::uint64_t maxCycles, ScanFn fn, void* user) {
  if (!initialised_ || fn == nullptr) return false;
  stop_.store(false, std::memory_order_relaxed);

  // 首拍立即执行：Start 把 deadline 指向 now+cycle，之后 WaitNext 睡到该 deadline。
  scheduler_.Start(CycleScheduler::Clock::now());
  for (std::uint64_t i = 0; i < maxCycles; ++i) {
    if (i > 0) {
      scheduler_.WaitNext();
    }
    if (stop_.load(std::memory_order_relaxed)) break;
    RunOneCycle(fn, user);
  }
  return true;
}

ScanLoopStats ScanLoop::GetStats() const noexcept {
  ScanLoopStats s;
  s.cycles = cycles_.load(std::memory_order_relaxed);
  s.latchFailures = latchFailures_.load(std::memory_order_relaxed);
  s.scanFaults = scanFaults_.load(std::memory_order_relaxed);
  s.commits = commits_.load(std::memory_order_relaxed);
  s.commitDropped = commitDropped_.load(std::memory_order_relaxed);
  s.maxExecUs = maxExecUs_.load(std::memory_order_relaxed);

  const std::uint64_t total = s.cycles;
  if (total == 0) return s;
  // P99：只用于发现“偶发长尾”，不替代 max。
  const double target = static_cast<double>(total) * 0.99;
  std::uint64_t cumulative = 0;
  for (std::size_t i = 0; i < kExecBuckets; ++i) {
    cumulative += execHist_[i].load(std::memory_order_relaxed);
    if (static_cast<double>(cumulative) >= target) {
      s.p99ExecUs = static_cast<std::int64_t>(i);
      break;
    }
  }
  return s;
}

}  // namespace ctrl
}  // namespace nexus
