#ifndef NEXUS_CTRL_IO_IMAGE_H
#define NEXUS_CTRL_IO_IMAGE_H

// B 方案（DCS-lite）M1：控制站 I/O 映像。
//
// 设计依据：docs/dcs/01-接口契约冻结-2026-11-23.md §1、设计稿 §4.1。
//
// 三条硬约束（缺一条就不能进控制路径）：
//   1. Init() 之后**运行期零分配**：所有槽位在 Init 里一次性分配，Publish/Latch
//      只做 memcpy 与原子操作；没有 new、没有 vector 扩容、没有字符串。
//   2. **不阻塞写者**：I/O 主站线程（写侧）绝不等待扫描线程（读侧）。读侧慢到
//      跨帧时，写侧丢弃旧槽（计入 dropped），而不是覆盖正在读的槽 —— 宁可丢一帧
//      并留下计数，也不制造数据竞争（seqlock 的 memcpy 并发读写在 C++ 内存模型
//      里是 UB，TSan 会报；本实现改用"槽位状态机"，从根上避免）。
//   3. **一帧要么完整、要么失败**：Latch 返回 false 时调用方必须保留上一帧，
//      不得把半帧当完整帧使用。
//
// 槽位状态机（单写者 / 单读者）：
//
//   Free --CAS--> Writing --写数据--> Published --CAS--> Reading --拷贝完--> Published
//
//   · 写者只挑 Free 槽；三个槽都被读侧/未发布占用 ⇒ 丢帧 + dropped++；
//   · 读者只 CAS Published→Reading，失败即重试（最多 4 次），仍失败返回 false；
//   · 写者永远不会写一个 Reading/Published 的槽 ⇒ 无并发读写，无 UB。

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

namespace nexus {
namespace ctrl {

// 点位类型与质量/原因码：与 core::TagType / TagQuality / TagValue::reason 对齐
// （src/core/model/nexus_tag.h）。控制站不直接使用 std::string 的 reason，
// 便于 32 B 定长条目与跨站二进制传输。
enum class PointType : std::uint8_t {
  Bool = 0,
  Int = 1,
  Float = 2,
  String = 3,  // 保留：控制路径不使用（字符串点位不进实时映像）
};

enum class Quality : std::uint8_t {
  Good = 0,
  Bad = 1,
  Uncertain = 2,
};

enum class Reason : std::uint8_t {
  None = 0,
  CommError,
  DeviceError,
  OutOfService,
  LastUsable,
  Limit,
  NotConnected,
  Timeout,
  BadStatus,
};

enum IoFlags : std::uint8_t {
  kFlagForced = 1u << 0,       // 人工强制（值不来自现场）
  kFlagStale = 1u << 1,        // 超龄（值保留，质量已降级）
  kFlagSubstituted = 1u << 2,  // 替代值（传感器故障策略）
};

// 32 B 定长条目：缓存行友好，可整块 memcpy / 直接上总线。
//
// 布局（编译期断言，见文件末尾）：
//   0  tagId(4) type(1) quality(1) reason(1) flags(1)   = 8
//   8  tsMonoMs(8)                                      = 16
//   16 tsEpochMs(8)                                     = 24
//   24 value (double / int64 联合)                       = 32
struct IoEntry {
  std::uint32_t tagId;
  PointType type;
  Quality quality;
  Reason reason;
  std::uint8_t flags;
  std::int64_t tsMonoMs;   // 采样时刻（单调钟，用于周期/超龄判定）
  std::int64_t tsEpochMs;  // 设备或系统时标（可能为 0；SOE 用，需 PTP）
  union {
    double f;
    std::int64_t i;  // Bool 用 0/1；Int 用原值
  } value;
};

static_assert(sizeof(IoEntry) == 32, "IoEntry 必须是 32 B（报文与 memcpy 契约）");
static_assert(offsetof(IoEntry, tsMonoMs) == 8, "IoEntry 布局漂移：tsMonoMs");
static_assert(offsetof(IoEntry, value) == 24, "IoEntry 布局漂移：value");
static_assert(std::is_trivially_copyable<IoEntry>::value, "IoEntry 必须可平凡拷贝");

// 便捷构造（不做堆分配；返回值为纯值）。
inline IoEntry MakeFloat(std::uint32_t tagId, double v, std::int64_t tsMonoMs,
                         Quality q = Quality::Good, Reason r = Reason::None) {
  IoEntry e{};
  e.tagId = tagId;
  e.type = PointType::Float;
  e.quality = q;
  e.reason = r;
  e.flags = 0;
  e.tsMonoMs = tsMonoMs;
  e.tsEpochMs = 0;
  e.value.f = v;
  return e;
}

inline IoEntry MakeInt(std::uint32_t tagId, std::int64_t v, std::int64_t tsMonoMs,
                       Quality q = Quality::Good, Reason r = Reason::None) {
  IoEntry e{};
  e.tagId = tagId;
  e.type = PointType::Int;
  e.quality = q;
  e.reason = r;
  e.flags = 0;
  e.tsMonoMs = tsMonoMs;
  e.tsEpochMs = 0;
  e.value.i = v;
  return e;
}

inline IoEntry MakeBool(std::uint32_t tagId, bool v, std::int64_t tsMonoMs,
                        Quality q = Quality::Good, Reason r = Reason::None) {
  IoEntry e{};
  e.tagId = tagId;
  e.type = PointType::Bool;
  e.quality = q;
  e.reason = r;
  e.flags = 0;
  e.tsMonoMs = tsMonoMs;
  e.tsEpochMs = 0;
  e.value.i = v ? 1 : 0;
  return e;
}

// 控制站 I/O 映像：三槽轮转 + 状态机（见文件头）。
//
// 用法：
//   IoImage in;
//   in.Init(5000);                       // 启动期一次
//   io_thread:  in.Publish(entries, n, now);
//   scan_thread: if (in.Latch(buf, cap, &n, &ts)) { /* 用这一帧 */ }
class IoImage {
 public:
  static constexpr std::size_t kSlotCount = 3;
  static constexpr int kMaxLatchRetries = 4;

  explicit IoImage() = default;

  IoImage(const IoImage&) = delete;
  IoImage& operator=(const IoImage&) = delete;

  // 一次性分配 kSlotCount × capacity 条目；capacity 必须 > 0。
  // 返回 false 时 error 带原因（仅用于启动期诊断，运行期不调用）。
  bool Init(std::size_t capacity, std::string* error = nullptr);

  std::size_t Capacity() const noexcept { return capacity_; }
  std::size_t SlotCount() const noexcept { return kSlotCount; }

  // 写侧（**单写者**：I/O 主站线程）。count > capacity 时拒绝（不截断）。
  // 返回 false 表示本帧未被接受（容量不足/无空闲槽），调用方应计丢帧。
  bool Publish(const IoEntry* entries, std::size_t count, std::int64_t tsMonoMs);

  // 读侧（**单读者**：扫描线程）。成功时 out[0..*countOut) 是完整一帧。
  // 失败表示本次没有可用快照，调用方必须保留上一帧（不得用半帧）。
  bool Latch(IoEntry* out, std::size_t outCapacity, std::size_t* countOut,
             std::int64_t* tsMonoMsOut) const;

  struct Stats {
    std::uint64_t published = 0;  // 成功发布的帧数
    std::uint64_t dropped = 0;    // 无空闲槽/容量不足导致的丢帧
    std::uint64_t rejected = 0;   // count > capacity 的非法帧（调用方缺陷）
    std::uint64_t reads = 0;      // 成功 Latch 次数
    std::uint64_t retries = 0;    // Latch 因槽位忙而重试的次数
    std::uint64_t latchFailures = 0;  // 重试耗尽仍失败（读侧慢于写侧 2 帧以上）
  };
  Stats GetStats() const noexcept;

  // 仅供测试/诊断：当前已发布槽号（kSlotCount 表示从未发布）。
  std::size_t LatestSlot() const noexcept { return latest_.load(std::memory_order_acquire); }

 private:
  enum class SlotState : std::uint32_t {
    Free = 0,
    Writing = 1,
    Published = 2,
    Reading = 3,
  };

  struct Slot {
    std::vector<IoEntry> entries;
    std::atomic<std::uint32_t> state{static_cast<std::uint32_t>(SlotState::Free)};
    std::size_t count = 0;
    std::int64_t tsMonoMs = 0;
  };

  bool AcquireFreeSlot(std::size_t* index) noexcept;

  // std::array 而非 vector：Slot 含 std::atomic（不可拷贝/移动），
  // vector::resize 会要求可移动构造；array 定长，Init 不做任何扩容。
  mutable std::array<Slot, kSlotCount> slots_;
  std::size_t capacity_ = 0;
  std::atomic<std::size_t> latest_{kSlotCount};  // 最近发布槽；sentinel = 未发布
  mutable std::atomic<std::uint64_t> published_{0};
  mutable std::atomic<std::uint64_t> dropped_{0};
  mutable std::atomic<std::uint64_t> rejected_{0};
  mutable std::atomic<std::uint64_t> reads_{0};
  mutable std::atomic<std::uint64_t> retries_{0};
  mutable std::atomic<std::uint64_t> latchFailures_{0};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_IO_IMAGE_H
