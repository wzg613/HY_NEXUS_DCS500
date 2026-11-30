#ifndef NEXUS_CTRL_EIP_ADAPTER_H
#define NEXUS_CTRL_EIP_ADAPTER_H

// B 方案（DCS-lite）M4：EtherNet/IP 适配器骨架（Scanner 侧）。
//
// 依赖注入：真正的协议栈通过 EipTransport 接口接入（可接 Apache-2.0 的
// EthernetIpCpp、商业栈或测试桩）。本类只负责：
//   · 连接/重连状态机（退避、计数、状态可观测）；
//   · 总线字节 ↔ IoEntry 的映射（Float 过程量，质量/原因码）。
//
// 不在本文件里绑定任何具体栈：这样 POC（eip-poc 工具）与产品（IoBus）共用
// 同一套状态机语义，且单元测试不需要网络。

#include "bus_diagnostics.h"
#include "eip_point_map.h"
#include "io_bus.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nexus {
namespace ctrl {

struct EipAdapterConfig {
  std::size_t inputPoints = 0;   // float 模式：输入点数（每点 4B）
  std::size_t outputPoints = 0;  // float 模式：输出点数
  std::int64_t reconnectMs = 500;   // 重连退避基数
  std::int64_t reconnectJitterMs = 0;  // 额外随机抖动（0=固定退避）

  // 非空时走“原始字节 + 点映射”模式（真实 I/O 模块：位打包/16 位）；
  // 为空时保持 float 直通（仿真对端 echo_module 用）。
  const PointMap* pointMap = nullptr;
};

// 协议栈最小接口（由具体实现适配：connect/open/read/write/up）。
class EipTransport {
 public:
  virtual ~EipTransport() = default;
  virtual bool Connect() = 0;          // TCP 会话
  virtual void Disconnect() = 0;       // 关闭会话
  virtual bool Open() = 0;             // Forward Open（Class 1）
  virtual bool Read(std::uint8_t* data, std::size_t len) = 0;   // T->O
  virtual bool Write(const std::uint8_t* data, std::size_t len) = 0;  // O->T
  virtual bool Up() const = 0;         // 连接仍然有效
  // 数据是否在推进（防止对端静默后继续返回最后一帧）。默认 true。
  virtual bool Healthy() const { return true; }
};

class EipAdapter : public IoBusAdapter {
 public:
  EipAdapter(EipTransport* transport, const EipAdapterConfig& config);

  const char* Name() const noexcept override { return "ethernet-ip"; }

  bool Connect(std::int64_t nowMs, char* error, std::size_t errorCap) override;
  void Poll(std::int64_t nowMs) override;
  bool ReadInputs(IoEntry* out, std::size_t capacity, std::size_t* countOut) override;
  bool WriteOutputs(const IoEntry* outputs, std::size_t count) override;

  BusState State() const noexcept override { return state_; }
  BusStats GetStats() const noexcept override { return stats_; }

  BusFault LastFault() const noexcept override { return fault_; }

 private:
  bool BringUp(char* error, std::size_t errorCap);
  std::int64_t NextAttemptMs(std::int64_t nowMs) noexcept;
  void Drop(std::int64_t nowMs);

  EipTransport* transport_ = nullptr;
  EipAdapterConfig cfg_{};
  BusState state_ = BusState::Down;
  BusStats stats_{};
  std::int64_t nextAttemptMs_ = 0;
  std::uint32_t rngState_ = 0x9E3779B9u;
  std::vector<std::uint8_t> rxBuf_;
  std::vector<std::uint8_t> txBuf_;
  bool initialised_ = false;
  BusFault fault_{};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_EIP_ADAPTER_H
