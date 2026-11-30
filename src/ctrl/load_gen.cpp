#include "load_gen.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>

namespace nexus {
namespace ctrl {

namespace {
using Clock = std::chrono::steady_clock;

std::int64_t NowUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             Clock::now().time_since_epoch())
      .count();
}

double BaseValue(std::size_t i, std::uint64_t cycle) {
  // 确定性、无需 sin 的开销：每点/每拍都可复现。
  const std::uint64_t x = static_cast<std::uint64_t>(i) * 31ull + cycle * 7ull;
  return static_cast<double>(x % 10000ull) * 0.01;
}

}  // namespace

bool LoadGenerator::Init(const LoadGenConfig& config, std::string* error) {
  if (config.points == 0 || config.points > 200000) {
    if (error != nullptr) *error = "load: points must be 1..200000";
    return false;
  }
  if (config.cycleMs < 1 || config.cycleMs > 60000) {
    if (error != nullptr) *error = "load: cycle-ms must be 1..60000";
    return false;
  }
  if (config.durationSec < 0) {
    if (error != nullptr) *error = "load: duration must be >= 0";
    return false;
  }
  cfg_ = config;

  ScanLoopConfig lc;
  lc.inputCapacity = cfg_.points;
  lc.outputCapacity = cfg_.points;
  lc.cycleMs = cfg_.cycleMs;
  lc.spinMarginUs = 100;
  if (!loop_.Init(lc, error)) return false;

  inFrame_.resize(cfg_.points);
  outBuf_.resize(cfg_.points);
  lastOut_.resize(cfg_.points);
  for (std::size_t i = 0; i < cfg_.points; ++i) {
    inFrame_[i] = MakeFloat(static_cast<std::uint32_t>(i + 1), 0.0, 0);
  }
  std::memset(execHist_, 0, sizeof(execHist_));
  cycles_ = 0;
  mismatches_ = 0;
  maxExecUs_ = 0;
  initialised_ = true;
  return true;
}

void LoadGenerator::FillInput(std::uint64_t cycle) {
  for (std::size_t i = 0; i < cfg_.points; ++i) {
    inFrame_[i].tagId = static_cast<std::uint32_t>(i + 1);
    inFrame_[i].type = PointType::Float;
    inFrame_[i].quality = Quality::Good;
    inFrame_[i].reason = Reason::None;
    inFrame_[i].flags = 0;
    inFrame_[i].tsMonoMs = static_cast<std::int64_t>(cycle);
    inFrame_[i].tsEpochMs = 0;
    inFrame_[i].value.f = BaseValue(i, cycle);
  }
}

bool LoadGenerator::ScanAll(const IoEntry* in, std::size_t inCount, IoEntry* out,
                            std::size_t* outCount, void* user) {
  (void)user;
  if (outCount == nullptr) return false;
  for (std::size_t i = 0; i < inCount; ++i) {
    out[i] = in[i];
    out[i].value.f = in[i].value.f * 2.0 + 1.0;
    out[i].quality = Quality::Good;
  }
  *outCount = inCount;
  return true;
}

void LoadGenerator::RecordExec(std::int64_t execUs) {
  if (execUs < 0) execUs = 0;
  if (execUs > maxExecUs_) maxExecUs_ = execUs;
  const std::size_t idx = static_cast<std::size_t>(execUs) < kExecBuckets
                              ? static_cast<std::size_t>(execUs)
                              : kExecBuckets - 1;
  ++execHist_[idx];
}

bool LoadGenerator::VerifyOnce(std::uint64_t cycle, const IoEntry* out, std::size_t n) {
  if (n != cfg_.points) {
    ++mismatches_;
    return false;
  }
  const std::size_t idx[3] = {0, cfg_.points / 2, cfg_.points - 1};
  bool ok = true;
  for (std::size_t k = 0; k < 3; ++k) {
    const std::size_t i = idx[k];
    const double expected = BaseValue(i, cycle) * 2.0 + 1.0;
    if (out[i].value.f != expected) {
      ++mismatches_;
      ok = false;
    }
  }
  return ok;
}

bool LoadGenerator::RunCycles(std::size_t cycles, LoadGenStats* stats) {
  if (!initialised_ || stats == nullptr) return false;
  loop_.WaitNextCycle();  // 只锚定

  for (std::size_t c = 0; c < cycles; ++c) {
    FillInput(c);
    const auto t0 = NowUs();
    const bool published =
        loop_.Input().Publish(inFrame_.data(), inFrame_.size(),
                              static_cast<std::int64_t>(c));
    loop_.RunOnce(ScanAll, this);
    std::size_t n = 0;
    std::int64_t ts = 0;
    const bool latched = loop_.Output().Latch(outBuf_.data(), outBuf_.size(), &n, &ts);
    const auto t1 = NowUs();
    RecordExec(t1 - t0);

    if (!published) ++mismatches_;  // 输入发布失败：这一拍不可信
    if (latched) {
      if (cfg_.verifyEvery != 0 && (c % cfg_.verifyEvery) == 0) {
        VerifyOnce(c, outBuf_.data(), n);
      }
      lastOutCount_ = n;
    }
    ++cycles_;
    loop_.WaitNextCycle();
  }

  const auto ls = loop_.GetStats();
  stats->cycles = cycles_;
  stats->mismatches = mismatches_;
  stats->latchFailures = ls.latchFailures;
  stats->scanFaults = ls.scanFaults;
  stats->maxExecUs = maxExecUs_;
  const auto sched = loop_.Scheduler().GetStats();
  stats->missedCycles = sched.missedTicks;
  stats->maxLateUs = sched.maxLateUs;
  stats->p99LateUs = sched.p99LateUs;
  stats->p999LateUs = sched.p999LateUs;

  // 执行耗时分位数
  std::uint64_t cumulative = 0;
  const std::uint64_t total = cycles_;
  auto percentile = [&](double p) -> std::int64_t {
    const double target = static_cast<double>(total) * p;
    cumulative = 0;
    for (std::size_t i = 0; i < kExecBuckets; ++i) {
      cumulative += execHist_[i];
      if (static_cast<double>(cumulative) >= target) return static_cast<std::int64_t>(i);
    }
    return static_cast<std::int64_t>(kExecBuckets - 1);
  };
  stats->p50ExecUs = percentile(0.50);
  stats->p99ExecUs = percentile(0.99);
  stats->p999ExecUs = percentile(0.999);
  return true;
}

bool LoadGenerator::Run(const std::string& csvPath, LoadGenStats* stats,
                        std::string* error) {
  if (!initialised_ || stats == nullptr) {
    if (error != nullptr) *error = "load: not initialised";
    return false;
  }

  if (!cfg_.threaded) {
    FILE* csv = nullptr;
    if (!csvPath.empty()) {
      csv = std::fopen(csvPath.c_str(), "w");
      if (csv == nullptr) {
        if (error != nullptr) *error = "load: cannot open csv " + csvPath;
        return false;
      }
      std::fprintf(csv, "cycle,exec_us,in_count,out_count\n");
    }

    loop_.WaitNextCycle();
    const auto start = Clock::now();
    std::uint64_t cycle = 0;
    for (;;) {
      FillInput(cycle);
      const auto t0 = NowUs();
      const bool published =
          loop_.Input().Publish(inFrame_.data(), inFrame_.size(),
                                static_cast<std::int64_t>(cycle));
      loop_.RunOnce(ScanAll, this);
      std::size_t n = 0;
      std::int64_t ts = 0;
      const bool latched = loop_.Output().Latch(outBuf_.data(), outBuf_.size(), &n, &ts);
      const auto t1 = NowUs();
      RecordExec(t1 - t0);
      if (!published) ++mismatches_;
      if (latched) {
        if (cfg_.verifyEvery != 0 && (cycle % cfg_.verifyEvery) == 0) {
          VerifyOnce(cycle, outBuf_.data(), n);
        }
        lastOutCount_ = n;
      }
      if (csv != nullptr) {
        std::fprintf(csv, "%llu,%lld,%zu,%zu\n",
                     static_cast<unsigned long long>(cycle),
                     static_cast<long long>(t1 - t0), inFrame_.size(), n);
      }
      ++cycles_;
      ++cycle;
      loop_.WaitNextCycle();

      const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                               Clock::now() - start)
                               .count();
      if (elapsed >= static_cast<std::int64_t>(cfg_.durationSec) * 1000) break;
    }
    if (csv != nullptr) std::fclose(csv);

    // 复用 RunCycles 的汇总逻辑：这里手工汇总（不能重跑一遍）。
    const auto ls = loop_.GetStats();
    const auto sched = loop_.Scheduler().GetStats();
    stats->cycles = cycles_;
    stats->mismatches = mismatches_;
    stats->latchFailures = ls.latchFailures;
    stats->scanFaults = ls.scanFaults;
    stats->missedCycles = sched.missedTicks;
    stats->maxExecUs = maxExecUs_;
    stats->maxLateUs = sched.maxLateUs;
    stats->p99LateUs = sched.p99LateUs;
    stats->p999LateUs = sched.p999LateUs;
    std::uint64_t cumulative = 0;
    auto percentile = [&](double p) -> std::int64_t {
      const double target = static_cast<double>(cycles_) * p;
      cumulative = 0;
      for (std::size_t i = 0; i < kExecBuckets; ++i) {
        cumulative += execHist_[i];
        if (static_cast<double>(cumulative) >= target) return static_cast<std::int64_t>(i);
      }
      return static_cast<std::int64_t>(kExecBuckets - 1);
    };
    stats->p50ExecUs = percentile(0.50);
    stats->p99ExecUs = percentile(0.99);
    stats->p999ExecUs = percentile(0.999);
    stats->actualSeconds = std::chrono::duration<double>(Clock::now() - start).count();
    stats->pointsPerSec = stats->actualSeconds > 0
                              ? static_cast<double>(cycles_ * cfg_.points) / stats->actualSeconds
                              : 0.0;
    return true;
  }

  // threaded：生产者持续刷新输入，消费者取输出，主线程按周期扫描。
  std::size_t count = static_cast<std::size_t>(
      std::max(1, (cfg_.durationSec * 1000) / cfg_.cycleMs));
  std::atomic<bool> stop{false};
  std::atomic<std::uint64_t> seq{0};

  std::thread producer([&]() {
    while (!stop.load(std::memory_order_relaxed)) {
      const std::uint64_t s = seq.fetch_add(1) + 1;
      FillInput(s);
      loop_.Input().Publish(inFrame_.data(), inFrame_.size(),
                            static_cast<std::int64_t>(s));
    }
  });
  std::thread consumer([&]() {
    std::vector<IoEntry> buf(cfg_.points);
    std::size_t n = 0;
    std::int64_t ts = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      loop_.Output().Latch(buf.data(), buf.size(), &n, &ts);
    }
  });

  const auto start = Clock::now();
  loop_.Run(count, ScanAll, this);
  stop.store(true, std::memory_order_relaxed);
  producer.join();
  consumer.join();

  const auto ls = loop_.GetStats();
  const auto sched = loop_.Scheduler().GetStats();
  stats->cycles = ls.cycles;
  stats->mismatches = mismatches_;
  stats->latchFailures = ls.latchFailures;
  stats->scanFaults = ls.scanFaults;
  stats->missedCycles = sched.missedTicks;
  stats->maxExecUs = ls.maxExecUs;
  stats->p99ExecUs = ls.p99ExecUs;
  stats->maxLateUs = sched.maxLateUs;
  stats->p99LateUs = sched.p99LateUs;
  stats->p999LateUs = sched.p999LateUs;
  stats->actualSeconds = std::chrono::duration<double>(Clock::now() - start).count();
  stats->pointsPerSec = stats->actualSeconds > 0
                            ? static_cast<double>(stats->cycles * cfg_.points) / stats->actualSeconds
                            : 0.0;
  return true;
}

}  // namespace ctrl
}  // namespace nexus
