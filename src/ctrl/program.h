#ifndef NEXUS_CTRL_PROGRAM_H
#define NEXUS_CTRL_PROGRAM_H

// B 方案（DCS-lite）M1：静态内存程序执行体。
//
// 定位：M1 的“扫描回调”实现——不是 IEC 61131-3 编译器（那是 M5）。
// 它只证明一件事：**在零分配、无异常、步数有界的执行体上，ScanLoop 能跑真实程序**。
//
// 硬约束：
//   · Load() 之后零分配：指令区、栈、输出值全部定长；
//   · 执行有步数上限（默认 4096），死循环变成可计数的故障而不是挂死；
//   · 不抛异常（目标编译 `-fno-exceptions -fno-rtti`），故障通过 Fault 码返回。
//
// 指令集刻意做到最小：栈式、16 B 一条、无函数调用/无间接跳转。
// 类型：M1 内部一律 double 运算；输入按 Float/Int/Bool 取值，输出一律 Float，
// 类型保真留给 M5 的编译器（现在做会引入未验证的类型系统）。

#include "io_image.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <atomic>
#include <utility>
#include <vector>

namespace nexus {
namespace ctrl {

enum class Op : std::uint8_t {
  Halt = 0,
  PushConst,  // arg: 无；imm: 常量
  LoadIn,     // arg: 输入下标
  StoreOut,   // arg: 输出槽下标
  LoadLocal,  // arg: 局部变量下标（M5）
  StoreLocal, // arg: 局部变量下标（M5）
  Add,
  Sub,
  Mul,
  Div,
  Min,
  Max,
  CmpLt,  // a < b ? 1 : 0（弹出 b、a）
  CmpEq,
  Jmp,  // arg: 目标指令下标
  Jz,   // arg: 目标；弹栈，为 0 则跳转
  Dup,
  Drop,
  Swap,
  Now,  // 单调时钟(ms),用于定时器/看门狗;不改变已有指令编码
  Trunc,  // 浮点截断取整
  Round,  // 浮点四舍五入
  Sel,    // g?in1:in0
  Mux,    // K 选 IN0..IN3
};

enum class Fault : std::uint8_t {
  None = 0,
  StepLimit,       // 超出步数上限（死循环/程序过长）
  StackOverflow,   // 表达式嵌套过深
  StackUnderflow,  // 指令与栈不平衡
  BadPc,           // 跳转越界，或代码结尾没有 Halt
  DivByZero,       // 除零（确定性故障，不产生 Inf/NaN）
  BadOp,           // 未定义指令
  OutputOverflow,  // StoreOut 下标 >= outputCount
  InputOutOfRange, // LoadIn 下标 >= 本拍输入条数
  LocalOutOfRange, // LoadLocal/StoreLocal 越界
  BadProgram,      // Load 参数非法
};

const char* ToString(Fault fault) noexcept;

struct Instr {
  Op op = Op::Halt;
  std::uint8_t reserved[3] = {0, 0, 0};
  std::uint32_t arg = 0;
  double imm = 0.0;
};

static_assert(sizeof(Instr) == 16, "Instr 必须是 16 B（指令区定长、可整块拷贝）");

struct VarInfo {
  std::string name;
  std::uint8_t type = 3;   // 0 bool,1 int,2 dint,3 real
  std::uint8_t scope = 2;  // 0 input,1 output,2 local
  std::uint16_t index = 0;
  bool forced = false;
  double forceValue = 0.0;
};

class Program {
 public:
  static constexpr std::size_t kStackCapacity = 32;
  static constexpr std::size_t kLocalCapacity = 64;

  Program() = default;
  Program(const Program&) = delete;
  Program& operator=(const Program&) = delete;

  // 载入程序：此处允许分配（组态下发时一次），Exec 之后零分配。
  // 返回 false 时 error 带原因；程序不会被部分载入。
  bool Load(const Instr* code, std::size_t count, std::size_t inputCount,
            std::size_t outputCount, std::string* error = nullptr);

  // M5：带局部变量（VAR）的载入；局部变量在 Exec 之间保持（PLC 静态变量语义）。
  bool LoadWithLocals(const Instr* code, std::size_t count, std::size_t inputCount,
                      std::size_t outputCount, std::size_t localCount,
                      std::string* error = nullptr);

  // 执行一次。成功：*outCount = outputCount，out[0..*outCount) 为输出（Float/Good）。
  // 失败：返回 false，LastFault() 给原因，输出内容未定义（调用方不得提交）。
  bool Exec(const IoEntry* in, std::size_t inCount, IoEntry* out, std::size_t outCapacity,
            std::size_t* outCount);

  // ScanFn 适配：user 必须是 Program*。要求 ScanLoop 的 outputCapacity >= 本程序输出数。
  static bool ScanThunk(const IoEntry* in, std::size_t inCount, IoEntry* out,
                        std::size_t* outCount, void* user);

  void SetMaxSteps(std::uint64_t steps) noexcept { maxSteps_ = steps == 0 ? 1 : steps; }
  std::uint64_t MaxSteps() const noexcept { return maxSteps_; }

  Fault LastFault() const noexcept { return lastFault_; }
  std::uint64_t LastSteps() const noexcept { return lastSteps_; }
  std::uint64_t Executions() const noexcept { return executions_; }
  std::uint64_t FaultCount() const noexcept { return faultCount_; }
  std::size_t InstructionCount() const noexcept { return code_.size(); }
  std::size_t InputCount() const noexcept { return inputCount_; }
  std::size_t OutputCount() const noexcept { return outputCount_; }
  std::size_t LocalCount() const noexcept { return localCount_; }
  double Local(std::size_t i) const noexcept { return i < localCount_ ? locals_[i] : 0.0; }
  void SetLocal(std::size_t i, double v) noexcept { if (i < localCount_) locals_[i] = v; }
  void SetRetainMask(const std::vector<std::uint8_t>& mask) { retainMask_ = mask; }
  void SetVarMeta(const std::vector<VarInfo>& vars) { vars_ = vars; forced_.assign(vars_.size(), false); forceValues_.assign(vars_.size(), 0.0); }
  const std::vector<VarInfo>& Vars() const noexcept { return vars_; }
  bool VarValue(const std::string& name, double* value, bool* forced) const noexcept;
  bool WriteVar(const std::string& name, double value, bool force) noexcept;
  bool ClearForce(const std::string& name) noexcept;
  std::vector<std::pair<std::string, double>> ForcedVars() const;
  bool Paused() const noexcept { return paused_.load(std::memory_order_acquire); }
  void RequestPause() noexcept { pauseReq_.store(true, std::memory_order_release); }
  void RequestResume() noexcept { pauseReq_.store(false, std::memory_order_release); stepReq_.store(false, std::memory_order_release); resumeReq_.store(true, std::memory_order_release); }
  void RequestStep() noexcept { pauseReq_.store(false, std::memory_order_release); stepReq_.store(true, std::memory_order_release); }
  bool SetBreakpoint(std::uint32_t pc, bool enabled) noexcept;
  bool IsBreakpoint(std::uint32_t pc) const noexcept;
  std::vector<std::uint32_t> Breakpoints() const;
  std::size_t PC() const noexcept { return pc_; }
  bool LocalRetained(std::size_t i) const noexcept {
    if (retainMask_.empty()) return true;
    if (i / 8 >= retainMask_.size()) return false;
    return (retainMask_[i / 8] & (1u << (i % 8))) != 0;
  }

 private:
  void ResetRuntime() noexcept;
  bool Faulted(Fault fault) noexcept;

  std::vector<Instr> code_;      // Load 时定长
  double stack_[kStackCapacity] = {0.0};
  double outputs_[64] = {0.0};   // 输出槽上限（M1：64 点/程序，够验证用）
  std::size_t stackTop_ = 0;
  std::size_t inputCount_ = 0;
  std::size_t outputCount_ = 0;
  std::size_t localCount_ = 0;
  double locals_[kLocalCapacity] = {0.0};
  std::vector<std::uint8_t> retainMask_;
  std::vector<VarInfo> vars_;
  std::vector<bool> forced_;
  std::vector<double> forceValues_;
  std::atomic<bool> paused_{false};
  std::atomic<bool> pauseReq_{false};
  std::atomic<bool> stepReq_{false};
  std::atomic<bool> resumeReq_{false};
  std::size_t pc_ = 0;
  bool inScan_ = false;
  bool skipBreakpoint_ = false;
  static constexpr std::size_t kMaxBreakpoints = 64;
  std::atomic<std::uint32_t> breakpoints_[kMaxBreakpoints] = {};
  std::atomic<std::uint32_t> breakpointCount_{0};
  double heldOutputs_[64] = {0.0};
  std::uint64_t maxSteps_ = 4096;
  std::uint64_t executions_ = 0;
  std::uint64_t faultCount_ = 0;
  std::uint64_t lastSteps_ = 0;
  Fault lastFault_ = Fault::None;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_PROGRAM_H
