#ifndef NEXUS_CTRL_STC_ST_COMPILER_H
#define NEXUS_CTRL_STC_ST_COMPILER_H

// M5 第 1 步：IEC 61131-3 ST 子集编译器（前端 + 代码生成）。
//
// 目标：把规格 04 定义的 ST 子集编译成 program.h 的 16 B 栈式指令。
// 约束：不抛异常（-fno-exceptions），错误通过 error 字符串返回；
//       编译期检查指令数 ≤1024、栈深 ≤32、输入/输出 ≤64。

#include "../program.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace stc {

enum class VarType : std::uint8_t { Bool, Int, DInt, Real };

struct StVar {
  std::string name;   // 大写规范化
  bool input = true;   // VAR_INPUT
  bool local = false;  // VAR（内部变量）
  std::uint32_t index = 0;
  VarType type = VarType::Real;
};

struct StProgram {
  std::vector<Instr> code;
  std::uint32_t inputCount = 0;
  std::uint32_t outputCount = 0;
  std::uint32_t localCount = 0;
  std::vector<StVar> vars;
  std::vector<std::uint8_t> retainMask;  // v2：每 bit 一个局部变量

  const StVar* Find(const std::string& name) const;
};

bool CompileSt(const std::string& source, StProgram* out, std::string* error);

const char* ToString(VarType type) noexcept;

}  // namespace stc
}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_STC_ST_COMPILER_H
