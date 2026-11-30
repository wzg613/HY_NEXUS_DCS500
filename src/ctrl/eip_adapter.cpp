#include "eip_adapter.h"

#include <cstdio>
#include <cstring>

namespace nexus {
namespace ctrl {

const char* ToString(BusState state) noexcept {
  switch (state) {
    case BusState::Down: return "down";
    case BusState::Connecting: return "connecting";
    case BusState::Up: return "up";
    case BusState::Reconnecting: return "reconnecting";
  }
  return "unknown";
}

EipAdapter::EipAdapter(EipTransport* transport, const EipAdapterConfig& config)
    : transport_(transport), cfg_(config) {
  if (cfg_.reconnectMs <= 0) cfg_.reconnectMs = 500;
  if (cfg_.reconnectJitterMs < 0) cfg_.reconnectJitterMs = 0;
  rngState_ ^= static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(this));
  if (cfg_.pointMap != nullptr) {
    rxBuf_.assign(cfg_.pointMap->inputBytes, 0);
    txBuf_.assign(cfg_.pointMap->outputBytes, 0);
    initialised_ = transport_ != nullptr && !rxBuf_.empty() && !txBuf_.empty();
  } else {
    rxBuf_.assign(cfg_.inputPoints * sizeof(float), 0);
    txBuf_.assign(cfg_.outputPoints * sizeof(float), 0);
    initialised_ = transport_ != nullptr && cfg_.inputPoints > 0 && cfg_.outputPoints > 0;
  }
}

std::int64_t EipAdapter::NextAttemptMs(std::int64_t nowMs) noexcept {
  std::int64_t jitter = 0;
  if (cfg_.reconnectJitterMs > 0) {
    // xorshift32：确定性、无分配；每个适配器种子不同，避免同步重连。
    rngState_ ^= rngState_ << 13;
    rngState_ ^= rngState_ >> 17;
    rngState_ ^= rngState_ << 5;
    jitter = static_cast<std::int64_t>(rngState_ % static_cast<std::uint32_t>(cfg_.reconnectJitterMs + 1));
  }
  return nowMs + cfg_.reconnectMs + jitter;
}

bool EipAdapter::BringUp(char* error, std::size_t errorCap) {
  if (!initialised_) {
    if (error != nullptr && errorCap > 0) std::snprintf(error, errorCap, "adapter not initialised");
    return false;
  }
  if (!transport_->Connect()) {
    if (error != nullptr && errorCap > 0) std::snprintf(error, errorCap, "eip: tcp connect failed");
    return false;
  }
  if (!transport_->Open()) {
    transport_->Disconnect();
    if (error != nullptr && errorCap > 0) std::snprintf(error, errorCap, "eip: forward open failed");
    return false;
  }
  return true;
}

bool EipAdapter::Connect(std::int64_t nowMs, char* error, std::size_t errorCap) {
  state_ = BusState::Connecting;
  if (!BringUp(error, errorCap)) {
    state_ = BusState::Down;
    nextAttemptMs_ = NextAttemptMs(nowMs);
    stats_.lastErrorMs = nowMs;
    return false;
  }
  state_ = BusState::Up;
  fault_ = FaultFor(state_, false, false);
  ++stats_.connects;
  return true;
}

void EipAdapter::Drop(std::int64_t nowMs) {
  transport_->Disconnect();
  state_ = BusState::Reconnecting;
  nextAttemptMs_ = NextAttemptMs(nowMs);
  ++stats_.losses;
  stats_.lastErrorMs = nowMs;
  fault_ = FaultFor(state_, false, false);
}

void EipAdapter::Poll(std::int64_t nowMs) {
  if (!initialised_) return;
  switch (state_) {
    case BusState::Down:
    case BusState::Reconnecting:
      if (nowMs >= nextAttemptMs_) {
        char err[96] = {0};
        if (!Connect(nowMs, err, sizeof(err))) {
          // 失败已在 Connect 里更新 nextAttempt；保持 Down 语义。
          if (state_ == BusState::Connecting) state_ = BusState::Down;
        }
      }
      break;
    case BusState::Connecting:
      break;
    case BusState::Up:
      if (!transport_->Up() || !transport_->Healthy()) Drop(nowMs);
      break;
  }
}

bool EipAdapter::ReadInputs(IoEntry* out, std::size_t capacity, std::size_t* countOut) {
  if (countOut == nullptr) return false;
  *countOut = 0;
  if (state_ != BusState::Up || out == nullptr) return false;
  if (cfg_.pointMap != nullptr) {
    if (!transport_->Read(rxBuf_.data(), rxBuf_.size())) {
      ++stats_.readFailures;
      fault_ = FaultFor(state_, true, false);
      return false;
    }
    return DecodeInputs(rxBuf_.data(), rxBuf_.size(), *cfg_.pointMap, out, capacity, countOut);
  }
  if (capacity < cfg_.inputPoints) return false;
  if (!transport_->Read(rxBuf_.data(), rxBuf_.size())) {
    ++stats_.readFailures;
    fault_ = FaultFor(state_, true, false);
    return false;
  }
  for (std::size_t i = 0; i < cfg_.inputPoints; ++i) {
    float value = 0.0f;
    std::memcpy(&value, rxBuf_.data() + i * sizeof(float), sizeof(float));
    out[i] = MakeFloat(static_cast<std::uint32_t>(i + 1), value, 0);
  }
  *countOut = cfg_.inputPoints;
  return true;
}

bool EipAdapter::WriteOutputs(const IoEntry* outputs, std::size_t count) {
  if (state_ != BusState::Up || outputs == nullptr) return false;
  if (cfg_.pointMap != nullptr) {
    if (!EncodeOutputs(outputs, count, *cfg_.pointMap, txBuf_.data(), txBuf_.size())) {
      ++stats_.writeFailures;
      fault_ = FaultFor(state_, false, true);
      return false;
    }
    if (!transport_->Write(txBuf_.data(), txBuf_.size())) {
      ++stats_.writeFailures;
      fault_ = FaultFor(state_, false, true);
      return false;
    }
    return true;
  }
  if (count > cfg_.outputPoints) count = cfg_.outputPoints;
  for (std::size_t i = 0; i < count; ++i) {
    const float value = outputs[i].type == PointType::Float
                            ? static_cast<float>(outputs[i].value.f)
                            : static_cast<float>(outputs[i].value.i);
    std::memcpy(txBuf_.data() + i * sizeof(float), &value, sizeof(float));
  }
  if (!transport_->Write(txBuf_.data(), txBuf_.size())) {
    ++stats_.writeFailures;
    fault_ = FaultFor(state_, false, true);
    return false;
  }
  return true;
}

}  // namespace ctrl
}  // namespace nexus
