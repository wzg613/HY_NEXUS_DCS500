#ifndef NEXUS_CTRL_EDS_POINTMAP_H
#define NEXUS_CTRL_EDS_POINTMAP_H

// B 方案（DCS-lite）M4-4：EDS + 模块布局 → 点映射表。
//
// EDS 只给“装配实例/字节数”，不给“哪几个字节是 DI、哪几个是 AI”。
// 本模块把两者合起来：
//   · EDS 提供输入/输出装配的总字节数与实例号；
//   · PointLayout 提供模块点数和字节偏移（来自厂商手册/EDS 的 Module 段）；
//   · 生成 PointMap（供 DecodeInputs/EncodeOutputs 使用），并校验总字节数。
//
// tagId 约定：DI 从 1、AI 从 101、DO 从 1001、AO 从 1101。

#include "eds_parser.h"
#include "eip_point_map.h"

#include <cstdint>
#include <string>

namespace nexus {
namespace ctrl {

struct PointLayout {
  std::uint32_t diCount = 16;
  std::uint32_t doCount = 16;
  std::uint32_t aiCount = 8;
  std::uint32_t aoCount = 8;
  std::uint32_t diByteOffset = 0;  // 位打包起点
  std::uint32_t aiByteOffset = 2;  // 16 位通道起点
  std::uint32_t doByteOffset = 0;
  std::uint32_t aoByteOffset = 2;
};

// 由 EDS 的输入/输出装配总字节数 + 布局生成点表；不一致时报错。
bool BuildPointMapFromEds(const EdsDevice& device, const PointLayout& layout,
                          PointMap* out, std::string* error);

// EDS 中某方向的装配总字节数（同方向多个装配时累加）。
std::uint32_t EdsBytes(const EdsDevice& device, bool input);

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_EDS_POINTMAP_H
