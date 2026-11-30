// B 方案（DCS-lite）M2：5000 点负载生成器 CLI。
//
// 用法：
//   nexus-ctrl-load --points 5000 --cycle-ms 100 --duration 60 --csv /tmp/load.csv
//   nexus-ctrl-load --points 5000 --cycle-ms 100 --duration 60 --threaded
//
// 输出：stdout 一行 JSON 摘要；--csv 时另写逐拍样本。

#include "load_gen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

int main(int argc, char** argv) {
  nexus::ctrl::LoadGenConfig cfg;
  std::string csv;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
    if (a == "--points") cfg.points = static_cast<std::size_t>(std::strtoul(next(), nullptr, 10));
    else if (a == "--cycle-ms") cfg.cycleMs = std::atoi(next());
    else if (a == "--duration") cfg.durationSec = std::atoi(next());
    else if (a == "--csv") csv = next();
    else if (a == "--threaded") cfg.threaded = true;
    else if (a == "--verify-every") cfg.verifyEvery = static_cast<std::size_t>(std::strtoul(next(), nullptr, 10));
    else if (a == "--help" || a == "-h") {
      std::printf(
          "usage: nexus-ctrl-load [--points N] [--cycle-ms M] [--duration SEC]\n"
          "                       [--threaded] [--verify-every N] [--csv PATH]\n");
      return 0;
    } else {
      std::fprintf(stderr, "load: unknown option %s\n", a.c_str());
      return 2;
    }
  }

  nexus::ctrl::LoadGenerator gen;
  std::string err;
  if (!gen.Init(cfg, &err)) {
    std::fprintf(stderr, "load: init failed: %s\n", err.c_str());
    return 1;
  }
  nexus::ctrl::LoadGenStats st;
  if (!gen.Run(csv, &st, &err)) {
    std::fprintf(stderr, "load: run failed: %s\n", err.c_str());
    return 1;
  }
  std::printf(
      "{\"points\":%zu,\"cycleMs\":%d,\"threaded\":%s,\"cycles\":%llu,"
      "\"seconds\":%.3f,\"pointsPerSec\":%.0f,\"mismatches\":%llu,"
      "\"latchFailures\":%llu,\"scanFaults\":%llu,\"missed\":%llu,"
      "\"execUs\":{\"max\":%lld,\"p50\":%lld,\"p99\":%lld,\"p999\":%lld},"
      "\"lateUs\":{\"max\":%lld,\"p99\":%lld,\"p999\":%lld}}\n",
      cfg.points, cfg.cycleMs, cfg.threaded ? "true" : "false",
      static_cast<unsigned long long>(st.cycles), st.actualSeconds, st.pointsPerSec,
      static_cast<unsigned long long>(st.mismatches),
      static_cast<unsigned long long>(st.latchFailures),
      static_cast<unsigned long long>(st.scanFaults),
      static_cast<unsigned long long>(st.missedCycles),
      static_cast<long long>(st.maxExecUs), static_cast<long long>(st.p50ExecUs),
      static_cast<long long>(st.p99ExecUs), static_cast<long long>(st.p999ExecUs),
      static_cast<long long>(st.maxLateUs), static_cast<long long>(st.p99LateUs),
      static_cast<long long>(st.p999LateUs));
  return (st.mismatches == 0 && st.scanFaults == 0) ? 0 : 1;
}
