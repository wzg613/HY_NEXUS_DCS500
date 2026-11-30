#ifndef NEXUS_CTRL_EDS_SLOTS_H
#define NEXUS_CTRL_EDS_SLOTS_H

// B 方案（DCS-lite）M4-2：EDS 装配 → 站表槽位。
//
// EDS 只描述“装配实例 + 字节数”，不描述点位语义；本层把它变成一张
// 稳定的槽表（方向/实例/字节偏移/字节数/tagId），供：
//   · EipAdapter 计算输入/输出点数（float 视图）；
//   · 后续 M4-2 的“点位表 → IoEntry”绑定。
//
// 约定：
//   · 输入 tagId 从 1 开始，输出从 10001 开始（与 M1 的 IoEntry tagId 空间兼容）；
//   · 每个方向内按实例号升序、字节偏移连续；
//   · 配置装配（Config）不进槽表，只统计字节数，避免误当过程量。

#include "eds_parser.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

struct EdsSlot {
  std::uint32_t tagId = 0;
  std::uint32_t instance = 0;
  std::uint32_t byteOffset = 0;
  std::uint32_t bytes = 0;
  bool input = true;
};

struct EdsSlotTable {
  std::vector<EdsSlot> slots;
  std::uint32_t inputBytes = 0;
  std::uint32_t outputBytes = 0;
  std::uint32_t configBytes = 0;
};

// 生成槽表；失败返回 false 并写 error。
bool BuildSlotTable(const EdsDevice& device, EdsSlotTable* out, std::string* error);

// 由槽表推出 EipAdapter 的点数；要求输入/输出字节数均为 4 的倍数。
bool EditsToAdapterPoints(const EdsSlotTable& table, std::uint32_t* inputPoints,
                          std::uint32_t* outputPoints, std::string* error);

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_EDS_SLOTS_H
