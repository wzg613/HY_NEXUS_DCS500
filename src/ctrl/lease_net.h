#ifndef NEXUS_CTRL_LEASE_NET_H
#define NEXUS_CTRL_LEASE_NET_H

// B 方案 M3：witness 租约的 UDP 客户端（控制路径里最小的“所有权”来源）。
//
// 为什么用 UDP 而不是 HTTP：控制站的续租不能有 5 s 超时/重试语义（现有
// engine_client.go 的教训）。witness 是**单张租约**，请求/响应各一个包，
// 丢包就让 TTL 兜底，不需要连接管理。
//
// 协议（小端，packed）：
//   Req : magic(4) type(1) pad(3) ttlMs(4) holder(24)
//   Resp: magic(4) granted(1) pad(3) epoch(8) remainingMs(4)

#include <cstdint>
#include <string>

namespace nexus {
namespace ctrl {

struct WitnessRequest {
  std::uint32_t magic;
  std::uint8_t type;  // 1 = acquire/renew, 2 = release
  std::uint8_t pad[3];
  std::uint32_t ttlMs;
  char holder[24];
};

struct WitnessResponse {
  std::uint32_t magic;
  std::uint8_t granted;
  std::uint8_t pad[3];
  std::uint64_t epoch;
  std::uint32_t remainingMs;
};

constexpr std::uint32_t kWitnessMagic = 0x3150574Eu;  // "NWP1" (LE)
constexpr std::uint8_t kWitnessAcquire = 1;
constexpr std::uint8_t kWitnessRelease = 2;

// 客户端：持有已连接的 UDP socket；Acquire 与静态回调都无分配。
class UdpLeaseClient {
 public:
  UdpLeaseClient() = default;
  ~UdpLeaseClient();

  UdpLeaseClient(const UdpLeaseClient&) = delete;
  UdpLeaseClient& operator=(const UdpLeaseClient&) = delete;

  // host 支持 "a.b.c.d"；timeoutMs 用于单次请求（默认 50ms）。
  bool Open(const std::string& host, std::uint16_t port, int timeoutMs = 50);
  void Close();

  bool Acquire(const char* holder, std::int64_t ttlMs, std::uint64_t* epochOut);
  void Release(const char* holder);

  // 适配 Redundancy::LeaseOps
  static bool AcquireThunk(void* ctx, const char* holder, std::int64_t ttlMs,
                           std::uint64_t* epochOut);

 private:
  int fd_ = -1;
  std::uint32_t seq_ = 0;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_LEASE_NET_H
