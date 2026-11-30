// B 方案 M3：witness 租约服务（单张租约，UDP，无业务数据）。
//
// 用法：nexus-ctrl-witness --port 47100
//
// 语义：
//   · acquire/renew（同 holder 重复调用 = 续租）：空闲、已过期或同一 holder ⇒ 授予；
//     否则拒绝，并回报 remainingMs（让被拒方知道还要等多久）；
//   · release：仅 holder 本人可释放；
//   · epoch 在“持有者变更”时 +1，单调递增 —— 用于对端判断“谁是新一代”。
//
// 它必须独立于两个控制器：否则 witness 与 owner 同死活，租约就失去意义。
// 生产上应放在第三台设备/管理网；M3 骨架先跑在开发机（.7）上。

#include "lease_net.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

using Clock = std::chrono::steady_clock;

struct State {
  char holder[24] = {0};
  Clock::time_point expiry{};
  std::uint64_t epoch = 0;
};

std::int64_t RemainingMs(const State& st, Clock::time_point now) {
  if (st.holder[0] == '\0' || now >= st.expiry) return 0;
  return std::chrono::duration_cast<std::chrono::milliseconds>(st.expiry - now).count();
}

}  // namespace

int main(int argc, char** argv) {
  std::uint16_t port = 47100;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--port" && i + 1 < argc) {
      port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
    } else if (a == "--help" || a == "-h") {
      std::printf("usage: nexus-ctrl-witness [--port N]\n");
      return 0;
    }
  }

  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) {
    std::perror("socket");
    return 1;
  }
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(port);
  if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    std::perror("bind");
    return 1;
  }
  std::printf("[witness] listening udp/%u\n", static_cast<unsigned>(port));
  std::fflush(stdout);

  State st;
  while (true) {
    nexus::ctrl::WitnessRequest req{};
    sockaddr_in peer{};
    socklen_t peerLen = sizeof(peer);
    const ssize_t n = ::recvfrom(fd, &req, sizeof(req), 0,
                                 reinterpret_cast<sockaddr*>(&peer), &peerLen);
    if (n != static_cast<ssize_t>(sizeof(req))) continue;
    if (req.magic != nexus::ctrl::kWitnessMagic) continue;
    req.holder[sizeof(req.holder) - 1] = '\0';

    const auto now = Clock::now();
    nexus::ctrl::WitnessResponse resp{};
    resp.magic = nexus::ctrl::kWitnessMagic;
    resp.epoch = st.epoch;

    const bool free = st.holder[0] == '\0' || now >= st.expiry;
    const bool same = std::strcmp(st.holder, req.holder) == 0;

    if (req.type == nexus::ctrl::kWitnessRelease) {
      if (same) {
        std::printf("[witness] release holder=%s epoch=%llu\n", st.holder,
                    static_cast<unsigned long long>(st.epoch));
        st.holder[0] = '\0';
        st.expiry = Clock::time_point{};
        resp.granted = 1;
      }
      resp.remainingMs = 0;
      std::fflush(stdout);
      ::sendto(fd, &resp, sizeof(resp), 0, reinterpret_cast<sockaddr*>(&peer), peerLen);
      continue;
    }

    if (free || same) {
      if (!same) {
        ++st.epoch;  // 持有者变更：新纪代
        std::snprintf(st.holder, sizeof(st.holder), "%s", req.holder);
        std::printf("[witness] grant holder=%s epoch=%llu ttl=%ums\n", st.holder,
                    static_cast<unsigned long long>(st.epoch),
                    static_cast<unsigned>(req.ttlMs));
      }
      const auto ttl = std::chrono::milliseconds(req.ttlMs == 0 ? 300 : req.ttlMs);
      st.expiry = now + ttl;
      resp.granted = 1;
      resp.epoch = st.epoch;
      resp.remainingMs = static_cast<std::uint32_t>(ttl.count());
    } else {
      resp.granted = 0;
      resp.remainingMs = static_cast<std::uint32_t>(RemainingMs(st, now));
      std::printf("[witness] deny holder=%s current=%s remaining=%ums\n", req.holder,
                  st.holder, resp.remainingMs);
    }
    std::fflush(stdout);
    ::sendto(fd, &resp, sizeof(resp), 0, reinterpret_cast<sockaddr*>(&peer), peerLen);
  }
  return 0;
}
