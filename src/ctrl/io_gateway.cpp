#include "io_gateway.h"

#include "bus_diagnostics.h"

#include <cstring>

namespace nexus {
namespace ctrl {

IoGateway::IoGateway(IoBusAdapter* bus, std::size_t capacity)
    : bus_(bus), capacity_(capacity) {}

bool IoGateway::Init(std::string* error) {
  if (bus_ == nullptr) {
    if (error != nullptr) *error = "io gateway: null bus";
    return false;
  }
  if (capacity_ == 0) {
    if (error != nullptr) *error = "io gateway: zero capacity";
    return false;
  }
  if (!image_.Init(capacity_, error)) return false;
  inBuf_.assign(capacity_, IoEntry{});
  outBuf_.assign(capacity_, IoEntry{});
  lastGood_.assign(capacity_, IoEntry{});
  return true;
}

void IoGateway::Step(std::int64_t nowMs) {
  if (bus_ == nullptr) return;
  bus_->Poll(nowMs);
  ++steps_;

  std::size_t n = 0;
  if (bus_->ReadInputs(inBuf_.data(), inBuf_.size(), &n) && n > 0) {
    std::memcpy(lastGood_.data(), inBuf_.data(), n * sizeof(IoEntry));
    lastGoodCount_ = n;
    image_.Publish(inBuf_.data(), n, nowMs);
  } else {
    // 读失败：沿用上一帧值，但质量/原因必须翻 Bad，不能让旧值冒充新值。
    if (lastGoodCount_ > 0) {
      std::memcpy(inBuf_.data(), lastGood_.data(), lastGoodCount_ * sizeof(IoEntry));
      MarkFault(inBuf_.data(), lastGoodCount_, bus_->LastFault().reason);
      image_.Publish(inBuf_.data(), lastGoodCount_, nowMs);
      ++badFrames_;
    }
  }

  if (bus_->State() == BusState::Up) {
    const std::size_t cap = outBuf_.size();
    std::size_t count = outCount_;
    if (count > cap) count = cap;
    if (count > 0) bus_->WriteOutputs(outBuf_.data(), count);
  }
}

void IoGateway::SetOutputs(const IoEntry* outputs, std::size_t count) {
  if (outputs == nullptr) return;
  if (count > outBuf_.size()) count = outBuf_.size();
  if (count > 0) std::memcpy(outBuf_.data(), outputs, count * sizeof(IoEntry));
  outCount_ = count;
}

}  // namespace ctrl
}  // namespace nexus
