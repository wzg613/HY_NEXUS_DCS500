#ifndef NEXUS_CTRL_IO_BUS_H
#define NEXUS_CTRL_IO_BUS_H

// B 方案（DCS-lite）M4：现场总线适配层接口。
//
// 目的：把“选哪条总线”从控制循环里隔离出去。IoImage/ScanLoop/1oo2 不感知
// PROFINET / EtherNet/IP / EtherCAT 的差异；适配器只负责：
//   · 连接与重连（带退避，状态可观测）；
//   · 周期输入 → IoEntry（质量/原因码）；
//   · IoEntry 输出 → 总线帧；
//   · 诊断/健康计数。
//
// 约束（与 01 契约一致）：
//   · 控制路径不抛异常：所有失败用返回值 + 计数器表达；
//   · 适配器可以分配（连接/组态阶段），但 **Read/Write 每周期不得分配**；
//   · 时间由调用方传入单调毫秒，便于确定性测试。

#include "io_image.h"

#include <cstddef>
#include <cstdint>

namespace nexus {
namespace ctrl {

enum class BusState : std::uint8_t {
  Down = 0,
  Connecting,
  Up,
  Reconnecting,
};

const char* ToString(BusState state) noexcept;

struct BusFault {
  Quality quality = Quality::Good;
  Reason reason = Reason::None;
};

struct BusConfig {
  std::size_t maxInputs = 0;   // 输入点上限（IoEntry 数）
  std::size_t maxOutputs = 0;  // 输出点上限
};

struct BusStats {
  std::uint64_t connects = 0;
  std::uint64_t losses = 0;
  std::uint64_t readFailures = 0;
  std::uint64_t writeFailures = 0;
  std::int64_t lastErrorMs = 0;
};

// 适配器接口。实现方（EipAdapter / PnAdapter / EcAdapter）只需实现这 5 个动作。
class IoBusAdapter {
 public:
  virtual ~IoBusAdapter() = default;

  virtual const char* Name() const noexcept = 0;

  // 建立连接（可阻塞，带超时）；失败时 error 写原因，返回 false。
  virtual bool Connect(std::int64_t nowMs, char* error, std::size_t errorCap) = 0;

  // 周期推进：连接维护/重连/取输入。调用方每周期调用一次。
  virtual void Poll(std::int64_t nowMs) = 0;

  // 读一帧输入；返回 false 表示本拍无有效数据（调用方沿用上一帧）。
  virtual bool ReadInputs(IoEntry* out, std::size_t capacity, std::size_t* countOut) = 0;

  // 写一帧输出；返回 false 表示写失败（调用方计数/告警）。
  virtual bool WriteOutputs(const IoEntry* outputs, std::size_t count) = 0;

  virtual BusState State() const noexcept = 0;
  virtual BusStats GetStats() const noexcept = 0;

  // 最近一次故障映射；默认 Good（无故障）。
  virtual BusFault LastFault() const noexcept { return BusFault{}; }
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_IO_BUS_H
