// B 方案 M1：控制周期 bench（导出 CSV，供性能报告与回归对比）。
//
// 用法：
//   nexus-ctrl-bench --cycles 100000 --points 8 --mode fast
//   nexus-ctrl-bench --cycles 3000  --cycle-ms 1 --points 8 --mode real --csv /tmp/x.csv
//   nexus-ctrl-bench --cycles 3000  --cycle-ms 1 --points 8 --mode inline --csv /tmp/x.csv
//
// fast：不睡眠，连续 Publish → RunOnce → Latch，测“执行路径吞吐/耗时分布”；
// real：生产者/消费者线程 + Run，测真实等待（线程调度本身会引入缺帧）；
// inline：单线程 Publish→RunOnce→Latch→WaitNextCycle，I/O 与扫描同优先级，
//       排除“辅助线程被饿”的干扰，是测调度迟到更干净的口径。
// 两者都是“当前主机口径”，不是 RT 指标；RT 结论必须在目标硬件 + PREEMPT_RT 上跑。
//
// 输出 CSV 两段：# 注释头 + bucket,count + summary 一行。

#include "scan_loop.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

bool PassThrough(const nexus::ctrl::IoEntry* in, std::size_t n,
                 nexus::ctrl::IoEntry* out, std::size_t* outN, void*) {
  for (std::size_t i = 0; i < n; ++i) out[i] = in[i];
  *outN = n;
  return true;
}

void FillFrame(std::vector<nexus::ctrl::IoEntry>* frame, std::uint64_t seq) {
  for (std::size_t i = 0; i < frame->size(); ++i) {
    (*frame)[i] = nexus::ctrl::MakeFloat(static_cast<std::uint32_t>(i + 1),
                                         static_cast<double>(seq + i), 1);
  }
}

void PrintCsv(const char* path, const char* mode, std::uint64_t cycles, int cycleMs,
              std::size_t points, const nexus::ctrl::ScanLoop& loop, bool withScheduler) {
  FILE* fp = stdout;
  if (path != nullptr && std::strcmp(path, "-") != 0) {
    fp = std::fopen(path, "w");
    if (fp == nullptr) {
      std::fprintf(stderr, "bench: cannot open %s\n", path);
      std::exit(2);
    }
  }
  const auto stats = loop.GetStats();
  std::fprintf(fp, "# bench_cycle v1\n");
  std::fprintf(fp, "# mode,%s\n", mode);
  std::fprintf(fp, "# cycles,%llu\n", static_cast<unsigned long long>(cycles));
  std::fprintf(fp, "# cycle_ms,%d\n", cycleMs);
  std::fprintf(fp, "# points,%zu\n", points);
  std::fprintf(fp, "bucket_us,exec_count\n");
  for (std::size_t i = 0; i < nexus::ctrl::ScanLoop::kExecBuckets; ++i) {
    const auto count = loop.ExecHistogramBucket(i);
    if (count != 0) std::fprintf(fp, "%zu,%llu\n", i, static_cast<unsigned long long>(count));
  }
  std::fprintf(fp, "# summary\n");
  std::fprintf(fp,
               "cycles,latch_failures,scan_faults,commits,commit_dropped,max_exec_us,"
               "p99_exec_us,max_late_us,p99_late_us,p999_late_us,late_ticks,missed_ticks\n");
  std::fprintf(fp, "%llu,%llu,%llu,%llu,%llu,%lld,%lld",
               static_cast<unsigned long long>(stats.cycles),
               static_cast<unsigned long long>(stats.latchFailures),
               static_cast<unsigned long long>(stats.scanFaults),
               static_cast<unsigned long long>(stats.commits),
               static_cast<unsigned long long>(stats.commitDropped),
               static_cast<long long>(stats.maxExecUs),
               static_cast<long long>(stats.p99ExecUs));
  if (withScheduler) {
    const auto sched = loop.Scheduler().GetStats();
    std::fprintf(fp, ",%lld,%lld,%lld,%llu,%llu", static_cast<long long>(sched.maxLateUs),
                 static_cast<long long>(sched.p99LateUs),
                 static_cast<long long>(sched.p999LateUs),
                 static_cast<unsigned long long>(sched.lateTicks),
                 static_cast<unsigned long long>(sched.missedTicks));
  } else {
    std::fprintf(fp, ",0,0,0,0,0");
  }
  std::fprintf(fp, "\n");
  if (fp != stdout) std::fclose(fp);
}

}  // namespace

int main(int argc, char** argv) {
  std::uint64_t cycles = 10000;
  int cycleMs = 100;
  std::size_t points = 8;
  std::string mode = "fast";
  const char* csvPath = nullptr;

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&](const char* name) -> const char* {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "bench: %s needs a value\n", name);
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--cycles") {
      cycles = std::strtoull(next("--cycles"), nullptr, 10);
    } else if (a == "--cycle-ms") {
      cycleMs = std::atoi(next("--cycle-ms"));
    } else if (a == "--points") {
      points = static_cast<std::size_t>(std::strtoul(next("--points"), nullptr, 10));
    } else if (a == "--mode") {
      mode = next("--mode");
    } else if (a == "--csv") {
      csvPath = next("--csv");
    } else if (a == "--help" || a == "-h") {
      std::fprintf(stdout,
                   "usage: nexus-ctrl-bench [--cycles N] [--cycle-ms M] [--points P]\n"
                   "                       [--mode fast|real] [--csv PATH|-]\n");
      return 0;
    } else {
      std::fprintf(stderr, "bench: unknown option %s\n", a.c_str());
      return 2;
    }
  }
  if (points == 0 || cycles == 0 || cycleMs < 1) {
    std::fprintf(stderr, "bench: cycles/points must be > 0, cycle-ms >= 1\n");
    return 2;
  }

  nexus::ctrl::ScanLoop loop;
  nexus::ctrl::ScanLoopConfig cfg;
  cfg.inputCapacity = points + 4;
  cfg.outputCapacity = points + 4;
  cfg.cycleMs = cycleMs;
  cfg.spinMarginUs = 100;
  std::string err;
  if (!loop.Init(cfg, &err)) {
    std::fprintf(stderr, "bench: init failed: %s\n", err.c_str());
    return 1;
  }

  std::vector<nexus::ctrl::IoEntry> frame(points);
  std::vector<nexus::ctrl::IoEntry> out(64);

  if (mode == "fast") {
    for (std::uint64_t i = 0; i < cycles; ++i) {
      FillFrame(&frame, i);
      if (!loop.Input().Publish(frame.data(), frame.size(), static_cast<std::int64_t>(i))) {
        std::fprintf(stderr, "bench: input publish failed at %llu\n",
                     static_cast<unsigned long long>(i));
        return 1;
      }
      loop.RunOnce(PassThrough, nullptr);
      std::size_t n = 0;
      std::int64_t ts = 0;
      loop.Output().Latch(out.data(), out.size(), &n, &ts);
    }
    PrintCsv(csvPath, "fast", cycles, cycleMs, points, loop, false);
    return 0;
  }

  if (mode == "inline") {
    loop.WaitNextCycle();  // 只锚定：首拍立即执行
    for (std::uint64_t i = 0; i < cycles; ++i) {
      FillFrame(&frame, i);
      loop.Input().Publish(frame.data(), frame.size(), static_cast<std::int64_t>(i));
      loop.RunOnce(PassThrough, nullptr);
      std::size_t n = 0;
      std::int64_t ts = 0;
      loop.Output().Latch(out.data(), out.size(), &n, &ts);
      loop.WaitNextCycle();
    }
    PrintCsv(csvPath, "inline", cycles, cycleMs, points, loop, true);
    return 0;
  }

  if (mode != "real") {
    std::fprintf(stderr, "bench: unknown mode %s\n", mode.c_str());
    return 2;
  }

  // real：生产者按“尽可能快”刷新输入（模拟 I/O 主站），消费者取走输出。
  std::atomic<bool> stop{false};
  std::thread producer([&]() {
    std::uint64_t seq = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      FillFrame(&frame, ++seq);
      loop.Input().Publish(frame.data(), frame.size(), static_cast<std::int64_t>(seq));
    }
  });
  std::thread consumer([&]() {
    std::vector<nexus::ctrl::IoEntry> buf(points + 4);
    std::size_t n = 0;
    std::int64_t ts = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      loop.Output().Latch(buf.data(), buf.size(), &n, &ts);
    }
  });

  loop.Run(cycles, PassThrough, nullptr);
  stop.store(true, std::memory_order_relaxed);
  producer.join();
  consumer.join();

  PrintCsv(csvPath, "real", cycles, cycleMs, points, loop, true);
  return 0;
}
