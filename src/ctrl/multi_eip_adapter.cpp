#include "multi_eip_adapter.h"

#include <algorithm>
#include <cstdio>

namespace nexus {
namespace ctrl {

MultiEipAdapter::MultiEipAdapter(std::vector<EipTransport*> transports,
                                 std::vector<std::size_t> pointsPerConn,
                                 std::int64_t reconnectMs, std::int64_t reconnectJitterMs) {
  const std::size_t n = std::min(transports.size(), pointsPerConn.size());
  adapters_.reserve(n);
  inPerConn_.reserve(n);
  outPerConn_.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    EipAdapterConfig cfg;
    cfg.inputPoints = pointsPerConn[i];
    cfg.outputPoints = pointsPerConn[i];
    cfg.reconnectMs = reconnectMs;
    cfg.reconnectJitterMs = reconnectJitterMs;
    adapters_.push_back(std::make_unique<EipAdapter>(transports[i], cfg));
    inPerConn_.push_back(pointsPerConn[i]);
    outPerConn_.push_back(pointsPerConn[i]);
    totalIn_ += pointsPerConn[i];
    totalOut_ += pointsPerConn[i];
  }
}

MultiEipAdapter::~MultiEipAdapter() = default;

bool MultiEipAdapter::Connect(std::int64_t nowMs, char* error, std::size_t errorCap) {
  bool all = true;
  for (auto& a : adapters_) {
    if (!a->Connect(nowMs, error, errorCap)) all = false;
  }
  return all;
}

void MultiEipAdapter::Poll(std::int64_t nowMs) {
  for (auto& a : adapters_) a->Poll(nowMs);
}

bool MultiEipAdapter::ReadInputs(IoEntry* out, std::size_t capacity, std::size_t* countOut) {
  if (countOut == nullptr) return false;
  *countOut = 0;
  if (out == nullptr || capacity < totalIn_) return false;

  std::size_t offset = 0;
  bool anyOk = false;
  for (std::size_t i = 0; i < adapters_.size(); ++i) {
    std::size_t n = 0;
    if (adapters_[i]->ReadInputs(out + offset, capacity - offset, &n) && n > 0) {
      anyOk = true;
      offset += n;
    } else {
      // 该连接无数据：填入坏质量占位，保持总长度稳定。
      const auto fault = adapters_[i]->LastFault();
      for (std::size_t k = 0; k < inPerConn_[i]; ++k) {
        out[offset + k] = IoEntry{};
        out[offset + k].quality = Quality::Bad;
        out[offset + k].reason = fault.reason;
      }
      offset += inPerConn_[i];
    }
  }
  *countOut = offset;
  return anyOk;
}

bool MultiEipAdapter::WriteOutputs(const IoEntry* outputs, std::size_t count) {
  if (outputs == nullptr) return false;
  std::size_t offset = 0;
  bool all = true;
  for (std::size_t i = 0; i < adapters_.size(); ++i) {
    std::size_t n = std::min(outPerConn_[i], count > offset ? count - offset : 0);
    if (n == 0) break;
    if (!adapters_[i]->WriteOutputs(outputs + offset, n)) all = false;
    offset += n;
  }
  return all;
}

BusState MultiEipAdapter::State() const noexcept {
  bool anyReconnect = false;
  for (const auto& a : adapters_) {
    if (a->State() == BusState::Reconnecting) anyReconnect = true;
    if (a->State() != BusState::Up) {
      return anyReconnect ? BusState::Reconnecting : a->State();
    }
  }
  return adapters_.empty() ? BusState::Down : BusState::Up;
}

BusStats MultiEipAdapter::GetStats() const noexcept {
  BusStats s{};
  for (const auto& a : adapters_) {
    const auto x = a->GetStats();
    s.connects += x.connects;
    s.losses += x.losses;
    s.readFailures += x.readFailures;
    s.writeFailures += x.writeFailures;
    s.lastErrorMs = std::max(s.lastErrorMs, x.lastErrorMs);
  }
  return s;
}

BusFault MultiEipAdapter::LastFault() const noexcept {
  for (const auto& a : adapters_) {
    const auto f = a->LastFault();
    if (f.quality != Quality::Good) return f;
  }
  return BusFault{};
}

}  // namespace ctrl
}  // namespace nexus
