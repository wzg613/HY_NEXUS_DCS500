#ifndef NEXUS_CTRL_MODBUS_SLAVE_H
#define NEXUS_CTRL_MODBUS_SLAVE_H

// 控制器对外 Modbus TCP 从站（M5 第 4 步：工程站/HMI 数据通道）。
//
// 固定 48 点映射（与 M4-4 IOP 配置一致）：
//   线圈(FC1/FC5) 位 0..15  = DI（只读）
//   线圈(FC1/FC5) 位 16..31 = DO（可写）
//   输入寄存器(FC4) 0..15   = AI0..7（float32 大端，每点 2 寄存器）
//   保持寄存器(FC3/FC6/FC16) 0..15 = AO0..7（float32 大端，可写）
//
// 只实现数据面需要的功能码：1/3/4/5/6/16；异常码 01/02/03/04。

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace nexus {
namespace ctrl {

class ModbusTcpSlave {
 public:
  static constexpr std::size_t kDiCount = 16;
  static constexpr std::size_t kDoCount = 16;
  static constexpr std::size_t kAiCount = 8;
  static constexpr std::size_t kAoCount = 8;

  ~ModbusTcpSlave() { Stop(); }

  bool Start(std::uint16_t port, std::string* error);
  void Stop();
  std::uint16_t Port() const noexcept { return port_; }

  void SetDi(std::size_t i, bool on);
  bool Di(std::size_t i) const;
  void SetDo(std::size_t i, bool on);
  void SetAi(std::size_t i, double v);
  double Ai(std::size_t i) const;

  void SetAo(std::size_t i, double v);
  double Ao(std::size_t i) const;
  bool Do(std::size_t i) const;

  // AO 被主站写入时回调（工程站/控制程序据此更新输出）。
  void SetAoHandler(std::function<void(std::size_t, double)> handler) {
    std::lock_guard<std::mutex> lock(mu_);
    aoHandler_ = std::move(handler);
  }

 private:
  void Loop();
  void ServeConn(int fd);
  int HandlePdu(const std::uint8_t* pdu, std::size_t len, std::uint8_t* out,
                std::size_t outCap);

  mutable std::mutex mu_;
  bool di_[kDiCount] = {false};
  bool do_[kDoCount] = {false};
  double ai_[kAiCount] = {0.0};
  double ao_[kAoCount] = {0.0};
  std::function<void(std::size_t, double)> aoHandler_;

  int listenFd_ = -1;
  std::uint16_t port_ = 0;
  std::thread thread_;
  std::atomic<bool> running_{false};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_MODBUS_SLAVE_H
