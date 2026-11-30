#ifndef NEXUS_CTRL_IO_GATEWAY_H
#define NEXUS_CTRL_IO_GATEWAY_H

// B 方案（DCS-lite）M4-2：I/O 网关（总线适配器 ↔ IoImage）。
//
// 一个 Step() 做三件事，全部在 **I/O 网关进程**里，不碰控制扫描线程：
//   1. 推进适配器（连接/重连）；
//   2. 读输入 → 质量/原因映射 → 发布到 IoImage（读失败时发布 Bad 帧，
//      保留上一帧值但把质量翻 Bad，避免上位机把旧值当新值）；
//   3. 把最近一次 SetOutputs 的输出写回总线。
//
// 约束：Step 内不得分配（缓冲在 Init 分配）；SetOutputs 只做 memcpy。

#include "eip_adapter.h"
#include "io_bus.h"
#include "io_image.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

class IoGateway {
 public:
  IoGateway(IoBusAdapter* bus, std::size_t capacity);

  bool Init(std::string* error = nullptr);

  // 周期调用（例如 100 ms）。nowMs 为单调毫秒。
  void Step(std::int64_t nowMs);

  // 控制侧下发输出（单写者）；count 超过 outputPoints 时截断。
  void SetOutputs(const IoEntry* outputs, std::size_t count);

  // 最近发布的输入帧（供测试/上位机）。
  bool LatchInputs(IoEntry* out, std::size_t cap, std::size_t* countOut,
                   std::int64_t* tsOut) const {
    return image_.Latch(out, cap, countOut, tsOut);
  }

  IoImage::Stats ImageStats() const noexcept { return image_.GetStats(); }
  const IoBusAdapter* Bus() const noexcept { return bus_; }

 private:
  IoBusAdapter* bus_ = nullptr;
  IoImage image_;
  std::size_t capacity_ = 0;
  std::vector<IoEntry> inBuf_;
  std::vector<IoEntry> outBuf_;
  std::vector<IoEntry> lastGood_;
  std::size_t lastGoodCount_ = 0;
  std::size_t outCount_ = 0;
  std::uint64_t steps_ = 0;
  std::uint64_t badFrames_ = 0;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_IO_GATEWAY_H
