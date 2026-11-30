// B 方案 M3：1oo2 控制节点（骨架）。
//
// 用法：
//   nexus-ctrl-node --id 1 --peer 192.168.1.10:47111 --witness 192.168.1.7:47100 \
//                   --bind 47111 --cycle-ms 100 --ttl-ms 300 [--duration 0]
//
// 行为：
//   · 每 cycle-ms 执行一次程序（常量 41+1=42，保证两机摘要可比）；
//   · 只有 Owner 才把输出写入输出映像并计数 driven；
//   · 每 20 ms 向对端发心跳（role/epoch/digest），每 5 ms 推进状态机；
//   · 每秒打印一行 JSON 状态；状态迁移立刻打印（带单调毫秒与墙钟）。
//
// 这是骨架：没有真实 I/O、没有配置下发、没有 1oo2 的表决硬件。它要证明的是
// “所有权唯一 + 失主后能接管 + 复活旧主会自隔离”，不是安全功能。

#include "cycle_scheduler.h"
#include "lease_net.h"
#include "program.h"
#include "redundancy.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

namespace {

using Clock = std::chrono::steady_clock;
using nexus::ctrl::IoEntry;
using nexus::ctrl::Program;

constexpr std::uint32_t kPeerMagic = 0x3145504Eu;  // "NPE1"

struct PeerMsg {
  std::uint32_t magic;
  std::uint8_t version;
  std::uint8_t role;
  std::uint16_t nodeId;
  std::uint32_t epoch;
  std::uint32_t cycleMs;
  std::uint64_t digest;
  std::uint32_t configVersion;
};

enum class FaultKind { None = 0, Witness, PeerTx, PeerRx, Diverge };

struct LeaseCtx {
  nexus::ctrl::UdpLeaseClient* client = nullptr;
  bool* block = nullptr;  // true = 模拟“witness 不可达”
};

bool LeaseThunk(void* ctx, const char* holder, std::int64_t ttlMs,
                std::uint64_t* epochOut) {
  auto* c = static_cast<LeaseCtx*>(ctx);
  if (c == nullptr || c->client == nullptr || c->block == nullptr) return false;
  if (*c->block) return false;
  return c->client->Acquire(holder, ttlMs, epochOut);
}

volatile std::sig_atomic_t g_stop = 0;
void OnSignal(int) { g_stop = 1; }

std::int64_t MonotonicMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             Clock::now().time_since_epoch())
      .count();
}

std::uint64_t DigestOf(const IoEntry* out, std::size_t n) {
  std::uint64_t h = 1469598103934665603ull;  // FNV-1a 64
  for (std::size_t i = 0; i < n; ++i) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(&out[i].value);
    for (std::size_t b = 0; b < sizeof(out[i].value); ++b) {
      h ^= p[b];
      h *= 1099511628211ull;
    }
    h ^= static_cast<unsigned char>(out[i].quality);
    h *= 1099511628211ull;
  }
  return h;
}

bool ParseEndpoint(const std::string& text, std::string* host, std::uint16_t* port) {
  const auto pos = text.rfind(':');
  if (pos == std::string::npos) return false;
  *host = text.substr(0, pos);
  *port = static_cast<std::uint16_t>(std::atoi(text.substr(pos + 1).c_str()));
  return !host->empty() && *port != 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::uint32_t nodeId = 1;
  std::string peerText;
  std::string witnessText = "127.0.0.1:47100";
  std::uint16_t bindPort = 47111;
  int cycleMs = 100;
  std::int64_t ttlMs = 300;
  int durationSec = 0;
  bool injectDiverge = false;
  FaultKind fault = FaultKind::None;
  int faultAfterSec = 0;
  std::uint32_t configVersion = 1;

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
    if (a == "--id") nodeId = static_cast<std::uint32_t>(std::atoi(next()));
    else if (a == "--peer") peerText = next();
    else if (a == "--witness") witnessText = next();
    else if (a == "--bind") bindPort = static_cast<std::uint16_t>(std::atoi(next()));
    else if (a == "--cycle-ms") cycleMs = std::atoi(next());
    else if (a == "--ttl-ms") ttlMs = std::atoll(next());
    else if (a == "--duration") durationSec = std::atoi(next());
    else if (a == "--inject-diverge") injectDiverge = true;
    else if (a == "--config-version") configVersion = static_cast<std::uint32_t>(std::atoi(next()));
    else if (a == "--fault") {
      const std::string f = next();
      if (f == "witness") fault = FaultKind::Witness;
      else if (f == "peer-tx") fault = FaultKind::PeerTx;
      else if (f == "peer-rx") fault = FaultKind::PeerRx;
      else if (f == "diverge") fault = FaultKind::Diverge;
      else fault = FaultKind::None;
    }
    else if (a == "--fault-after") faultAfterSec = std::atoi(next());
    else if (a == "--help" || a == "-h") {
      std::printf(
          "usage: nexus-ctrl-node --id N --peer IP:PORT [--witness IP:PORT]\n"
          "                       [--bind PORT] [--cycle-ms M] [--ttl-ms T]\n"
          "                       [--duration SEC] [--inject-diverge]\n"
          "                       [--fault none|witness|peer-tx|peer-rx|diverge]\n"
          "                       [--fault-after SEC] [--config-version N]\n");
      return 0;
    }
  }
  if (peerText.empty()) {
    std::fprintf(stderr, "node: --peer is required\n");
    return 2;
  }
  std::string peerHost;
  std::uint16_t peerPort = 0;
  if (!ParseEndpoint(peerText, &peerHost, &peerPort)) {
    std::fprintf(stderr, "node: bad --peer %s\n", peerText.c_str());
    return 2;
  }
  std::string witnessHost;
  std::uint16_t witnessPort = 0;
  if (!ParseEndpoint(witnessText, &witnessHost, &witnessPort)) {
    std::fprintf(stderr, "node: bad --witness %s\n", witnessText.c_str());
    return 2;
  }

  // 对端心跳 socket（非阻塞）。
  const int peerFd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (peerFd < 0) {
    std::perror("socket");
    return 1;
  }
  sockaddr_in bindAddr{};
  bindAddr.sin_family = AF_INET;
  bindAddr.sin_addr.s_addr = htonl(INADDR_ANY);
  bindAddr.sin_port = htons(bindPort);
  if (::bind(peerFd, reinterpret_cast<sockaddr*>(&bindAddr), sizeof(bindAddr)) != 0) {
    std::perror("bind");
    return 1;
  }
  const int flags = ::fcntl(peerFd, F_GETFL, 0);
  ::fcntl(peerFd, F_SETFL, flags | O_NONBLOCK);

  sockaddr_in peerAddr{};
  peerAddr.sin_family = AF_INET;
  peerAddr.sin_port = htons(peerPort);
  ::inet_pton(AF_INET, peerHost.c_str(), &peerAddr.sin_addr);

  nexus::ctrl::UdpLeaseClient lease;
  if (!lease.Open(witnessHost, witnessPort, 80)) {
    std::fprintf(stderr, "node: cannot open witness %s:%u\n", witnessHost.c_str(),
                 static_cast<unsigned>(witnessPort));
    return 1;
  }

  // 程序：41 + 1 = 42（常量，保证两机摘要可比）。
  Program program;
  {
    using nexus::ctrl::Instr;
    using nexus::ctrl::Op;
    Instr code[4] = {{Op::PushConst, {0, 0, 0}, 0, 41.0},
                     {Op::PushConst, {0, 0, 0}, 0, 1.0},
                     {Op::Add, {0, 0, 0}, 0, 0.0},
                     {Op::Halt, {0, 0, 0}, 0, 0.0}};
    std::string err;
    if (!program.Load(code, 4, 1, 1, &err)) {
      std::fprintf(stderr, "node: program load failed: %s\n", err.c_str());
      return 1;
    }
  }

  nexus::ctrl::RedundancyConfig rcfg;
  rcfg.nodeId = nodeId;
  rcfg.ttlMs = ttlMs;
  rcfg.renewMs = ttlMs / 3;
  rcfg.peerDeadMs = 3 * 30;
  rcfg.cooldownMs = ttlMs;
  bool witnessBlocked = false;  // --fault witness 时置 true（模拟 witness 不可达）
  LeaseCtx leaseCtx{&lease, &witnessBlocked};
  nexus::ctrl::LeaseOps ops;
  ops.acquire = &LeaseThunk;
  ops.ctx = &leaseCtx;

  nexus::ctrl::Redundancy red;
  red.SetConfigVersion(configVersion);
  const std::int64_t startMs = MonotonicMs();
  if (!red.Init(rcfg, ops, startMs)) {
    std::fprintf(stderr, "node: redundancy init failed (check ttl/renew)\n");
    return 2;
  }
  std::printf("[node %u] start role=%s epoch=%llu\n", nodeId,
              nexus::ctrl::ToString(red.GetRole()),
              static_cast<unsigned long long>(red.Epoch()));
  std::fflush(stdout);

  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);

  IoEntry input[1] = {nexus::ctrl::MakeFloat(1, 0.0, 0)};
  IoEntry output[4];
  std::size_t outCount = 0;
  std::uint64_t digest = 0;
  bool faultActive = false;
  std::uint64_t execFaults = 0;
  std::uint64_t driven = 0;
  std::uint64_t cycles = 0;
  std::int64_t nextCycleMs = startMs;
  std::int64_t lastPeerSentMs = 0;
  std::int64_t lastLogMs = 0;
  auto lastRole = red.GetRole();
  bool peerAlive = false;
  char holder[24];
  std::snprintf(holder, sizeof(holder), "node-%u", static_cast<unsigned>(nodeId));

  while (g_stop == 0) {
    const std::int64_t now = MonotonicMs();
    if (durationSec > 0 && now - startMs >= static_cast<std::int64_t>(durationSec) * 1000) break;
    if (!faultActive && fault != FaultKind::None &&
        now - startMs >= static_cast<std::int64_t>(faultAfterSec) * 1000) {
      faultActive = true;
      witnessBlocked = (fault == FaultKind::Witness);
      std::printf("[node %u] FAULT %s activated mono=%lld\n", nodeId,
                  fault == FaultKind::Witness ? "witness"
                  : fault == FaultKind::PeerTx ? "peer-tx"
                  : fault == FaultKind::PeerRx ? "peer-rx" : "diverge",
                  static_cast<long long>(now));
      std::fflush(stdout);
    }

    // 收对端心跳
    for (;;) {
      PeerMsg msg{};
      const ssize_t n = ::recv(peerFd, &msg, sizeof(msg), 0);
      if (n != static_cast<ssize_t>(sizeof(msg))) break;
      if (msg.magic != kPeerMagic) continue;
      if (faultActive && fault == FaultKind::PeerRx) continue;
      peerAlive = true;
      red.OnPeerHeartbeat(now,
                          msg.role == static_cast<std::uint8_t>(nexus::ctrl::Role::Owner),
                          msg.epoch, msg.digest, msg.configVersion,
                          msg.role == static_cast<std::uint8_t>(nexus::ctrl::Role::Isolated));
    }

    red.Tick(now, digest);
    if (red.GetRole() != lastRole) {
      std::printf("[node %u] ROLE %s -> %s (%s) mono=%lld wall=%lld peerAge=%lld\n",
                  nodeId, nexus::ctrl::ToString(lastRole),
                  nexus::ctrl::ToString(red.GetRole()), red.LastReason(),
                  static_cast<long long>(now),
                  static_cast<long long>(std::time(nullptr) * 1000),
                  static_cast<long long>(red.PeerAgeMs(now)));
      std::fflush(stdout);
      lastRole = red.GetRole();
    }

    // 周期：两机都算（影子也要算，才能比摘要），但只有 Owner 提交输出。
    if (now >= nextCycleMs) {
      nextCycleMs += cycleMs;
      if (now - nextCycleMs > cycleMs * 4) nextCycleMs = now + cycleMs;  // 长时间阻塞后重锚
      if (program.Exec(input, 1, output, 4, &outCount)) {
        digest = DigestOf(output, outCount);
      } else {
        digest = 0;  // 执行故障：摘要置 0，让对端能看出“这一拍不可比”
        ++execFaults;
      }
      if ((injectDiverge && (now - startMs) > 5000) ||
          (faultActive && fault == FaultKind::Diverge)) {
        digest ^= 0x1ull;  // 仅注入用：制造“两机输出不一致”
      }
      ++cycles;
      if (red.IsOwner()) {
        ++driven;  // 骨架：真实 I/O 写入在 M4；这里只证明“只有 Owner 在驱动”
      }
    }

    // 心跳
    if (now - lastPeerSentMs >= 20) {
      lastPeerSentMs = now;
      PeerMsg msg{};
      msg.magic = kPeerMagic;
      msg.version = 1;
      msg.role = static_cast<std::uint8_t>(red.GetRole());
      msg.nodeId = static_cast<std::uint16_t>(nodeId);
      msg.epoch = static_cast<std::uint32_t>(red.Epoch());
      msg.cycleMs = static_cast<std::uint32_t>(cycleMs);
      msg.digest = digest;
      msg.configVersion = configVersion;
      if (faultActive && fault == FaultKind::PeerTx) {
        // 注入：不再发心跳（对端会判失联），但本机仍可续租。
      } else {
      ::sendto(peerFd, &msg, sizeof(msg), 0, reinterpret_cast<sockaddr*>(&peerAddr),
               sizeof(peerAddr));
      }
    }

    if (now - lastLogMs >= 1000) {
      lastLogMs = now;
      const auto& st = red.GetStats();
      std::printf(
          "{\"mono\":%lld,\"wall\":%lld,\"node\":%u,\"role\":\"%s\",\"epoch\":%llu,"
          "\"cycles\":%llu,\"driven\":%llu,\"peer\":%s,\"digest\":\"%016llx\","
          "\"trans\":%llu,\"denied\":%llu,\"lost\":%llu,\"takeover\":%llu,"
          "\"diverged\":%llu,\"dual\":%llu,\"execFaults\":%llu,\"cfgMismatch\":%llu,\"yield\":%llu}\n",
          static_cast<long long>(now), static_cast<long long>(std::time(nullptr)),
          nodeId, nexus::ctrl::ToString(red.GetRole()),
          static_cast<unsigned long long>(red.Epoch()),
          static_cast<unsigned long long>(cycles),
          static_cast<unsigned long long>(driven), peerAlive ? "true" : "false",
          static_cast<unsigned long long>(digest),
          static_cast<unsigned long long>(st.transitions),
          static_cast<unsigned long long>(st.leaseDenied),
          static_cast<unsigned long long>(st.leaseLost),
          static_cast<unsigned long long>(st.takenOver),
          static_cast<unsigned long long>(st.diverged),
          static_cast<unsigned long long>(st.dualOwnerSeen),
          static_cast<unsigned long long>(execFaults),
          static_cast<unsigned long long>(st.configMismatch),
          static_cast<unsigned long long>(st.handoverIsolated));
      std::fflush(stdout);
    }

    ::usleep(5000);
  }

  std::printf("[node %u] exit role=%s driven=%llu reason=%s\n", nodeId,
              nexus::ctrl::ToString(red.GetRole()),
              static_cast<unsigned long long>(driven),
              red.LastReason());
  std::fflush(stdout);
  lease.Release(holder);  // 便于重启；TTL 仍兜底
  ::close(peerFd);
  return 0;
}
