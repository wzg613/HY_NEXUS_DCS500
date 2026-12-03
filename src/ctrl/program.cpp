#include "program.h"

#include <chrono>
#include <cmath>

namespace nexus {
namespace ctrl {

namespace {
constexpr std::size_t kMaxInstructions = 1024;
constexpr std::size_t kMaxOutputs = 64;
}  // namespace

const char* ToString(Fault fault) noexcept {
  switch (fault) {
    case Fault::None: return "none";
    case Fault::StepLimit: return "step_limit";
    case Fault::StackOverflow: return "stack_overflow";
    case Fault::StackUnderflow: return "stack_underflow";
    case Fault::BadPc: return "bad_pc";
    case Fault::DivByZero: return "div_by_zero";
    case Fault::BadOp: return "bad_op";
    case Fault::OutputOverflow: return "output_overflow";
    case Fault::InputOutOfRange: return "input_out_of_range";
    case Fault::BadProgram: return "bad_program";
  }
  return "unknown";
}

bool Program::Load(const Instr* code, std::size_t count, std::size_t inputCount,
                   std::size_t outputCount, std::string* error) {
  return LoadWithLocals(code, count, inputCount, outputCount, 0, error);
}

bool Program::LoadWithLocals(const Instr* code, std::size_t count, std::size_t inputCount,
                             std::size_t outputCount, std::size_t localCount,
                             std::string* error) {
  if (code == nullptr || count == 0 || count > kMaxInstructions) {
    if (error != nullptr) *error = "program: code null/empty/too large";
    return false;
  }
  if (outputCount == 0 || outputCount > kMaxOutputs) {
    if (error != nullptr) *error = "program: outputCount out of range (1..64)";
    return false;
  }
  if (localCount > kLocalCapacity) {
    if (error != nullptr) *error = "program: localCount out of range (0..64)";
    return false;
  }
  if (inputCount > 4096) {
    if (error != nullptr) *error = "program: inputCount too large";
    return false;
  }
  // 载入期允许一次分配；Exec 不再分配。
  code_.assign(code, code + count);
  inputCount_ = inputCount;
  outputCount_ = outputCount;
  localCount_ = localCount;
  for (std::size_t i = 0; i < kLocalCapacity; ++i) locals_[i] = 0.0;
  lastFault_ = Fault::None;
  lastSteps_ = 0;
  executions_ = 0;
  faultCount_ = 0;
  return true;
}

void Program::ResetRuntime() noexcept {
  stackTop_ = 0;
  for (std::size_t i = 0; i < outputCount_ && i < kMaxOutputs; ++i) outputs_[i] = 0.0;
}

bool Program::Faulted(Fault fault) noexcept {
  lastFault_ = fault;
  ++faultCount_;
  return false;
}

bool Program::IsBreakpoint(std::uint32_t pc) const noexcept {
  const std::uint32_t n = breakpointCount_.load(std::memory_order_acquire);
  for (std::uint32_t i = 0; i < n && i < kMaxBreakpoints; ++i) {
    if (breakpoints_[i].load(std::memory_order_acquire) == pc) return true;
  }
  return false;
}

bool Program::SetBreakpoint(std::uint32_t pc, bool enabled) noexcept {
  std::uint32_t n = breakpointCount_.load(std::memory_order_acquire);
  if (enabled) {
    if (IsBreakpoint(pc)) return true;
    if (n >= kMaxBreakpoints) return false;
    breakpoints_[n].store(pc, std::memory_order_release);
    breakpointCount_.store(n + 1, std::memory_order_release);
    return true;
  }
  for (std::uint32_t i = 0; i < n; ++i) {
    if (breakpoints_[i].load(std::memory_order_acquire) == pc) {
      breakpoints_[i].store(breakpoints_[n - 1].load(std::memory_order_acquire), std::memory_order_release);
      breakpointCount_.store(n - 1, std::memory_order_release);
      return true;
    }
  }
  return true;
}

std::vector<std::uint32_t> Program::Breakpoints() const {
  std::vector<std::uint32_t> out;
  const std::uint32_t n = breakpointCount_.load(std::memory_order_acquire);
  for (std::uint32_t i = 0; i < n && i < kMaxBreakpoints; ++i) out.push_back(breakpoints_[i].load(std::memory_order_acquire));
  return out;
}

bool Program::Exec(const IoEntry* in, std::size_t inCount, IoEntry* out,
                   std::size_t outCapacity, std::size_t* outCount) {
  if (outCount == nullptr) return false;
  *outCount = 0;
  if (code_.empty()) return Faulted(Fault::BadProgram);

  const std::int64_t ts = inCount > 0 ? in[0].tsMonoMs : 0;
  auto writeHeld = [&]() -> bool {
    if (outputCount_ > outCapacity) {
      Faulted(Fault::OutputOverflow);
      return false;
    }
    for (std::size_t i = 0; i < outputCount_; ++i) {
      out[i] = MakeFloat(static_cast<std::uint32_t>(i + 1), heldOutputs_[i], ts);
    }
    *outCount = outputCount_;
    return true;
  };
  if (paused_.load(std::memory_order_acquire)) {
    if (resumeReq_.exchange(false)) {
      paused_.store(false, std::memory_order_release);
      skipBreakpoint_ = true;
    } else if (!stepReq_.load(std::memory_order_acquire)) {
      return writeHeld();
    }
  }
  const bool stepping = stepReq_.exchange(false);
  if (!stepping && pauseReq_.exchange(false)) {
    paused_.store(true, std::memory_order_release);
    return writeHeld();
  }
  if (!inScan_) {
    ResetRuntime();
    pc_ = 0;
    inScan_ = true;
    lastFault_ = Fault::None;
    lastSteps_ = 0;
    ++executions_;
  }

  auto push = [this](double v) -> bool {
    if (stackTop_ >= kStackCapacity) {
      Faulted(Fault::StackOverflow);
      return false;
    }
    stack_[stackTop_++] = v;
    return true;
  };
  auto pop = [this](double* v) -> bool {
    if (stackTop_ == 0) {
      Faulted(Fault::StackUnderflow);
      return false;
    }
    *v = stack_[--stackTop_];
    return true;
  };

  for (;;) {
    if (lastSteps_ >= maxSteps_) {
      Faulted(Fault::StepLimit);
      return false;
    }
    ++lastSteps_;
    if (pc_ >= code_.size()) {
      // 代码结尾没有 Halt：视为程序缺陷（而不是“跑到头就算成功”）。
      Faulted(Fault::BadPc);
      return false;
    }
    if (!stepping && !skipBreakpoint_ && IsBreakpoint(static_cast<std::uint32_t>(pc_))) {
      paused_.store(true, std::memory_order_release);
      return writeHeld();
    }
    skipBreakpoint_ = false;
    const Instr& ins = code_[pc_];
    switch (ins.op) {
      case Op::Halt: {
        for (std::size_t i = 0; i < vars_.size() && i < forced_.size(); ++i) {
          if (forced_[i] && vars_[i].scope == 2 && vars_[i].index < localCount_) {
            locals_[vars_[i].index] = forceValues_[i];
          }
        }
        if (outputCount_ > outCapacity) {
          Faulted(Fault::OutputOverflow);
          return false;
        }
        for (std::size_t i = 0; i < outputCount_; ++i) {
          heldOutputs_[i] = outputs_[i];
          out[i] = MakeFloat(static_cast<std::uint32_t>(i + 1), outputs_[i], ts);
        }
        *outCount = outputCount_;
        inScan_ = false;
        pc_ = 0;
        paused_.store(false, std::memory_order_release);
        return true;
      }
      case Op::PushConst:
        if (!push(ins.imm)) return false;
        break;
      case Op::Trunc: {
        double x = 0.0;
        if (!pop(&x)) return false;
        if (!push(std::trunc(x))) return false;
        break;
      }
      case Op::Round: {
        double x = 0.0;
        if (!pop(&x)) return false;
        if (!push(std::round(x))) return false;
        break;
      }
      case Op::Sel: {
        double b = 0.0, a = 0.0, g = 0.0;
        if (!pop(&b) || !pop(&a) || !pop(&g)) return false;
        if (!push(g != 0.0 ? b : a)) return false;
        break;
      }
      case Op::Mux: {
        double in3 = 0.0, in2 = 0.0, in1 = 0.0, in0 = 0.0, k = 0.0;
        if (!pop(&in3) || !pop(&in2) || !pop(&in1) || !pop(&in0) || !pop(&k)) return false;
        const int idx = static_cast<int>(k);
        double v = in0;
        if (idx == 1) v = in1;
        else if (idx == 2) v = in2;
        else if (idx == 3) v = in3;
        if (!push(v)) return false;
        break;
      }
      case Op::Now: {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now().time_since_epoch())
                            .count();
        if (!push(static_cast<double>(ms))) return false;
        break;
      }
      case Op::LoadIn: {
        if (ins.arg >= inCount) {
          Faulted(Fault::InputOutOfRange);
          return false;
        }
        const IoEntry& e = in[ins.arg];
        double v = 0.0;
        switch (e.type) {
          case PointType::Float: v = e.value.f; break;
          case PointType::Int:
          case PointType::Bool: v = static_cast<double>(e.value.i); break;
          default: v = 0.0; break;
        }
        if (!std::isfinite(v)) v = 0.0;  // NaN/Inf 不进运算：控制路径不猜
        if (!push(v)) return false;
        break;
      }
      case Op::LoadLocal: {
        if (ins.arg >= localCount_) {
          Faulted(Fault::LocalOutOfRange);
          return false;
        }
        if (!push(locals_[ins.arg])) return false;
        break;
      }
      case Op::StoreLocal: {
        if (ins.arg >= localCount_) {
          Faulted(Fault::LocalOutOfRange);
          return false;
        }
        double v = 0.0;
        if (!pop(&v)) return false;
        locals_[ins.arg] = v;
        break;
      }
      case Op::StoreOut: {
        if (ins.arg >= outputCount_) {
          Faulted(Fault::OutputOverflow);
          return false;
        }
        double v = 0.0;
        if (!pop(&v)) return false;
        outputs_[ins.arg] = v;
        break;
      }
      case Op::Add:
      case Op::Sub:
      case Op::Mul:
      case Op::Div:
      case Op::Min:
      case Op::Max:
      case Op::CmpLt:
      case Op::CmpEq: {
        double b = 0.0;
        double a = 0.0;
        if (!pop(&b) || !pop(&a)) return false;
        double r = 0.0;
        switch (ins.op) {
          case Op::Add: r = a + b; break;
          case Op::Sub: r = a - b; break;
          case Op::Mul: r = a * b; break;
          case Op::Div:
            if (b == 0.0) {
              Faulted(Fault::DivByZero);
              return false;
            }
            r = a / b;
            break;
          case Op::Min: r = (a < b) ? a : b; break;
          case Op::Max: r = (a > b) ? a : b; break;
          case Op::CmpLt: r = (a < b) ? 1.0 : 0.0; break;
          case Op::CmpEq: r = (a == b) ? 1.0 : 0.0; break;
          default: break;
        }
        if (!std::isfinite(r)) {
          // 溢出/非法结果：确定性故障，不把 Inf/NaN 写进过程。
          Faulted(Fault::BadOp);
          return false;
        }
        if (!push(r)) return false;
        break;
      }
      case Op::Jmp: {
        if (ins.arg >= code_.size()) {
          Faulted(Fault::BadPc);
          return false;
        }
        pc_ = ins.arg;
        continue;  // 不执行 ++pc_
      }
      case Op::Jz: {
        double v = 0.0;
        if (!pop(&v)) return false;
        if (ins.arg >= code_.size()) {
          Faulted(Fault::BadPc);
          return false;
        }
        if (v == 0.0) {
          pc_ = ins.arg;
          continue;
        }
        break;
      }
      case Op::Swap: {
        if (stackTop_ < 2) {
          Faulted(Fault::StackUnderflow);
          return false;
        }
        const double t = stack_[stackTop_ - 1];
        stack_[stackTop_ - 1] = stack_[stackTop_ - 2];
        stack_[stackTop_ - 2] = t;
        break;
      }
      case Op::Dup: {
        if (stackTop_ == 0) {
          Faulted(Fault::StackUnderflow);
          return false;
        }
        if (!push(stack_[stackTop_ - 1])) return false;
        break;
      }
      case Op::Drop: {
        double ignored = 0.0;
        if (!pop(&ignored)) return false;
        break;
      }
      default:
        Faulted(Fault::BadOp);
        return false;
    }
    ++pc_;
    if (stepping) {
      paused_.store(true, std::memory_order_release);
      return writeHeld();
    }
    if (pauseReq_.exchange(false)) {
      paused_.store(true, std::memory_order_release);
      return writeHeld();
    }
  }
}

bool Program::ScanThunk(const IoEntry* in, std::size_t inCount, IoEntry* out,
                        std::size_t* outCount, void* user) {
  auto* program = static_cast<Program*>(user);
  if (program == nullptr) return false;
  return program->Exec(in, inCount, out, program->OutputCount(), outCount);
}

bool Program::VarValue(const std::string& name, double* value, bool* forced) const noexcept {
  for (std::size_t i = 0; i < vars_.size(); ++i) {
    if (vars_[i].name != name) continue;
    if (vars_[i].scope != 2 || vars_[i].index >= localCount_) return false;
    if (value != nullptr) *value = locals_[vars_[i].index];
    if (forced != nullptr) *forced = i < forced_.size() ? forced_[i] : false;
    return true;
  }
  return false;
}

bool Program::WriteVar(const std::string& name, double value, bool force) noexcept {
  for (std::size_t i = 0; i < vars_.size(); ++i) {
    if (vars_[i].name != name) continue;
    if (vars_[i].scope != 2 || vars_[i].index >= localCount_) return false;
    locals_[vars_[i].index] = value;
    if (i < forced_.size()) {
      forced_[i] = force;
      forceValues_[i] = value;
    }
    return true;
  }
  return false;
}

bool Program::ClearForce(const std::string& name) noexcept {
  for (std::size_t i = 0; i < vars_.size(); ++i) {
    if (vars_[i].name == name && i < forced_.size()) {
      forced_[i] = false;
      return true;
    }
  }
  return false;
}

std::vector<std::pair<std::string, double>> Program::ForcedVars() const {
  std::vector<std::pair<std::string, double>> out;
  for (std::size_t i = 0; i < vars_.size() && i < forced_.size(); ++i) {
    if (forced_[i]) out.emplace_back(vars_[i].name, forceValues_[i]);
  }
  return out;
}

}  // namespace ctrl
}  // namespace nexus
