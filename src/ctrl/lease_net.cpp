#include "lease_net.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace nexus {
namespace ctrl {

UdpLeaseClient::~UdpLeaseClient() { Close(); }

bool UdpLeaseClient::Open(const std::string& host, std::uint16_t port, int timeoutMs) {
  Close();
  fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd_ < 0) return false;

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
    Close();
    return false;
  }
  if (::connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    Close();
    return false;
  }
  timeval tv{};
  tv.tv_sec = timeoutMs / 1000;
  tv.tv_usec = (timeoutMs % 1000) * 1000;
  ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  return true;
}

void UdpLeaseClient::Close() {
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
}

bool UdpLeaseClient::Acquire(const char* holder, std::int64_t ttlMs,
                             std::uint64_t* epochOut) {
  if (fd_ < 0 || holder == nullptr || epochOut == nullptr) return false;
  WitnessRequest req{};
  req.magic = kWitnessMagic;
  req.type = kWitnessAcquire;
  req.ttlMs = static_cast<std::uint32_t>(ttlMs < 0 ? 0 : ttlMs);
  std::strncpy(req.holder, holder, sizeof(req.holder) - 1);

  if (::send(fd_, &req, sizeof(req), 0) != static_cast<ssize_t>(sizeof(req))) {
    return false;
  }
  WitnessResponse resp{};
  const ssize_t n = ::recv(fd_, &resp, sizeof(resp), 0);
  if (n != static_cast<ssize_t>(sizeof(resp)) || resp.magic != kWitnessMagic) {
    return false;
  }
  if (resp.granted == 0) return false;
  *epochOut = resp.epoch;
  return true;
}

void UdpLeaseClient::Release(const char* holder) {
  if (fd_ < 0 || holder == nullptr) return;
  WitnessRequest req{};
  req.magic = kWitnessMagic;
  req.type = kWitnessRelease;
  std::strncpy(req.holder, holder, sizeof(req.holder) - 1);
  ::send(fd_, &req, sizeof(req), 0);
  // 释放不要求确认：TTL 会兜底。
}

bool UdpLeaseClient::AcquireThunk(void* ctx, const char* holder, std::int64_t ttlMs,
                                  std::uint64_t* epochOut) {
  auto* client = static_cast<UdpLeaseClient*>(ctx);
  if (client == nullptr) return false;
  return client->Acquire(holder, ttlMs, epochOut);
}

}  // namespace ctrl
}  // namespace nexus
