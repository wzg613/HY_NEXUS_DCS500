#include "io_image.h"

#include <cstring>

namespace nexus {
namespace ctrl {

bool IoImage::Init(std::size_t capacity, std::string* error) {
  if (capacity == 0) {
    if (error != nullptr) *error = "io image capacity must be > 0";
    return false;
  }
  if (capacity_ != 0) {
    if (error != nullptr) *error = "io image already initialised";
    return false;
  }
  capacity_ = capacity;
  for (auto& slot : slots_) {
    // reserve 而非 resize：entries 的“有效长度”由 count 决定，拷贝只碰前 count 条。
    // reserve 保证 Init 之后不再分配（容量已定），符合“运行期零分配”。
    slot.entries.reserve(capacity);
    slot.state.store(static_cast<std::uint32_t>(SlotState::Free),
                     std::memory_order_relaxed);
    slot.count = 0;
    slot.tsMonoMs = 0;
  }
  latest_.store(kSlotCount, std::memory_order_release);
  return true;
}

bool IoImage::AcquireFreeSlot(std::size_t* index) noexcept {
  for (std::size_t i = 0; i < slots_.size(); ++i) {
    std::uint32_t expected = static_cast<std::uint32_t>(SlotState::Free);
    if (slots_[i].state.compare_exchange_strong(expected,
                                                static_cast<std::uint32_t>(SlotState::Writing),
                                                std::memory_order_acq_rel,
                                                std::memory_order_relaxed)) {
      *index = i;
      return true;
    }
  }
  return false;
}

bool IoImage::Publish(const IoEntry* entries, std::size_t count,
                      std::int64_t tsMonoMs) {
  if (entries == nullptr && count != 0) {
    rejected_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  if (count > capacity_) {
    // 明确拒绝而不是截断：截断的帧在控制路径上是“悄悄少了点”，比丢帧更难查。
    rejected_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  std::size_t index = 0;
  if (!AcquireFreeSlot(&index)) {
    // 三个槽都被占：读侧落后两帧以上，或上一帧尚未被读走。
    // 丢帧可观测（dropped），绝不覆盖正在读的槽。
    dropped_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }

  Slot& slot = slots_[index];
  if (count != 0) {
    std::memcpy(slot.entries.data(), entries, count * sizeof(IoEntry));
  }
  slot.count = count;
  slot.tsMonoMs = tsMonoMs;
  slot.state.store(static_cast<std::uint32_t>(SlotState::Published),
                   std::memory_order_release);
  latest_.store(index, std::memory_order_release);
  published_.fetch_add(1, std::memory_order_relaxed);
  return true;
}

bool IoImage::Latch(IoEntry* out, std::size_t outCapacity, std::size_t* countOut,
                    std::int64_t* tsMonoMsOut) const {
  if (countOut == nullptr || tsMonoMsOut == nullptr) return false;
  if (latest_.load(std::memory_order_acquire) >= slots_.size()) {
    // 从未发布：调用方保留上一帧（启动首帧前属正常）。
    return false;
  }
  for (int attempt = 0; attempt < kMaxLatchRetries; ++attempt) {
    // 选帧：优先 latest_；若它刚被别的读者消费（或正被写者复用），退化为
    // “所有 Published 槽里 ts 最新的那一帧”。槽位成功读出后归还 Free，
    // 写者随即可以复用 —— 这样三槽足够支撑“写快读慢”而不丢帧。
    std::size_t index = latest_.load(std::memory_order_acquire);
    if (index >= slots_.size()) return false;
    auto is_published = [this](std::size_t i) {
      return slots_[i].state.load(std::memory_order_acquire) ==
             static_cast<std::uint32_t>(SlotState::Published);
    };
    if (!is_published(index)) {
      std::size_t best = slots_.size();
      std::int64_t bestTs = 0;
      for (std::size_t i = 0; i < slots_.size(); ++i) {
        if (!is_published(i)) continue;
        const std::int64_t ts = slots_[i].tsMonoMs;
        if (best == slots_.size() || ts > bestTs) {
          best = i;
          bestTs = ts;
        }
      }
      if (best == slots_.size()) return false;  // 没有任何已发布帧
      index = best;
    }

    Slot& slot = slots_[index];
    std::uint32_t expected = static_cast<std::uint32_t>(SlotState::Published);
    if (!slot.state.compare_exchange_strong(expected,
                                            static_cast<std::uint32_t>(SlotState::Reading),
                                            std::memory_order_acquire,
                                            std::memory_order_relaxed)) {
      // 写者刚把这一槽挑走（或另一读者正在读——单读者契约下不应发生）。
      retries_.fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    if (slot.count > outCapacity) {
      // 调用方缓冲太小：不消费这一帧（还回 Published），并暴露配置错误。
      slot.state.store(static_cast<std::uint32_t>(SlotState::Published),
                       std::memory_order_release);
      latchFailures_.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    if (slot.count != 0) {
      std::memcpy(out, slot.entries.data(), slot.count * sizeof(IoEntry));
    }
    *countOut = slot.count;
    *tsMonoMsOut = slot.tsMonoMs;
    // 成功读出 = 消费：槽位归还，写者可立即复用（不会覆盖正在拷贝的数据，
    // 因为 state 在 memcpy 之后才置 Free）。
    slot.state.store(static_cast<std::uint32_t>(SlotState::Free),
                     std::memory_order_release);
    reads_.fetch_add(1, std::memory_order_relaxed);
    return true;
  }
  latchFailures_.fetch_add(1, std::memory_order_relaxed);
  return false;
}

IoImage::Stats IoImage::GetStats() const noexcept {
  Stats s;
  s.published = published_.load(std::memory_order_relaxed);
  s.dropped = dropped_.load(std::memory_order_relaxed);
  s.rejected = rejected_.load(std::memory_order_relaxed);
  s.reads = reads_.load(std::memory_order_relaxed);
  s.retries = retries_.load(std::memory_order_relaxed);
  s.latchFailures = latchFailures_.load(std::memory_order_relaxed);
  return s;
}

}  // namespace ctrl
}  // namespace nexus
