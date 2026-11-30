#ifndef NEXUS_CTRL_MULTI_EIP_ADAPTER_H
#define NEXUS_CTRL_MULTI_EIP_ADAPTER_H

// B 方案（DCS-lite）M4-2：多连接 EtherNet/IP 适配器。
//
// 为什么需要：Forward Open 的连接尺寸字段只有 9 bit（≤511 B），单连接
// 最多约 124 个 float 点。1000/5000 点必须拆成多条连接（每条 ≤ 约 100 点），
// 本类把 N 条 EipAdapter 聚合成一个 IoBusAdapter：
//   · ReadInputs：按连接顺序拼接；
//   · WriteOutputs：按容量切分；
//   · State：全部 Up 才算 Up；任一 Reconnecting 则 Reconnecting；
//   · Stats/Fault：求和 / 取最严重。
//
// 约束：连接数在构造时固定；Step 无分配；单线程调用（网关线程）。

#include "eip_adapter.h"
#include "io_bus.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace nexus {
namespace ctrl {

class MultiEipAdapter : public IoBusAdapter {
 public:
  // transports[i] 与 pointsPerConn[i] 一一对应；所有权转移。
  MultiEipAdapter(std::vector<EipTransport*> transports,
                  std::vector<std::size_t> pointsPerConn, std::int64_t reconnectMs,
                  std::int64_t reconnectJitterMs = 0);
  ~MultiEipAdapter() override;

  const char* Name() const noexcept override { return "ethernet-ip-multi"; }
  bool Connect(std::int64_t nowMs, char* error, std::size_t errorCap) override;
  void Poll(std::int64_t nowMs) override;
  bool ReadInputs(IoEntry* out, std::size_t capacity, std::size_t* countOut) override;
  bool WriteOutputs(const IoEntry* outputs, std::size_t count) override;
  BusState State() const noexcept override;
  BusStats GetStats() const noexcept override;
  BusFault LastFault() const noexcept override;

  std::size_t ConnectionCount() const noexcept { return adapters_.size(); }
  std::size_t TotalInputPoints() const noexcept { return totalIn_; }
  std::size_t TotalOutputPoints() const noexcept { return totalOut_; }

 private:
  std::vector<std::unique_ptr<EipAdapter>> adapters_;
  std::vector<std::size_t> inPerConn_;
  std::vector<std::size_t> outPerConn_;
  std::size_t totalIn_ = 0;
  std::size_t totalOut_ = 0;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_MULTI_EIP_ADAPTER_H
