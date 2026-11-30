#ifndef NEXUS_CTRL_STC_PROGRAM_PACKAGE_H
#define NEXUS_CTRL_STC_PROGRAM_PACKAGE_H

// M5 第 2 步：程序包（.nsc）序列化/校验。
//
// 线上格式（小端，定长头 + 指令区）：
//   0  magic[4] = "NSB1"
//   4  u16 version = 1
//   6  u16 localCount（v1 起使用；旧包为 0）
//   8  u32 inputCount
//   12 u32 outputCount
//   16 u32 instrCount
//   20 u32 payloadBytes (instrCount * 16)
//   24 u32 crc32（对 payload 计算，IEEE 802.3，初值 0xFFFFFFFF，异或输出）
//   28 payload: Instr[instrCount]
//
// 校验项：magic/version、长度一致、instrCount ≤1024、IO ≤64、Halt 结尾、
// CRC 匹配。任何一项失败都拒绝整包，不做部分载入。

#include "st_compiler.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace stc {

constexpr std::size_t kPackageHeaderSize = 28;
constexpr std::uint16_t kPackageVersion = 1;

bool SerializeProgram(const StProgram& program, std::vector<std::uint8_t>* out,
                      std::string* error);

// 解析并校验；成功时填 out（含 code 与计数），symbols 不在包里。
bool ParseProgramPackage(const std::uint8_t* data, std::size_t size, StProgram* out,
                         std::string* error);

std::uint32_t Crc32(const std::uint8_t* data, std::size_t size) noexcept;

}  // namespace stc
}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_STC_PROGRAM_PACKAGE_H
