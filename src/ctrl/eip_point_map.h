#ifndef NEXUS_CTRL_EIP_POINT_MAP_H
#define NEXUS_CTRL_EIP_POINT_MAP_H

// B 方案（DCS-lite）M4-4：EtherNet/IP 装配字节 ↔ IoEntry 的点映射。
//
// 为什么需要：真实 I/O 模块不是“每点 4 字节 float”：
//   · 16DI/16DO 是位打包（1 字节 8 点）；
//   · 8AI/8AO 是 16 位/通道（2 字节）；
//   · 有的模块用 32 位 float 或 1 字节/点。
// 本模块用一张表描述“哪个 tagId 在哪个字节/位、什么类型”，
// 网关按表解码输入、编码输出。
//
// 约定：
//   · CIP 数据按小端（EtherNet/IP 线序）；
//   · Bool 用 bitOffset（0..7）指向字节内位；
//   · 表在启动期构建，运行期只读、零分配；
//   · 越界/类型不符返回 false，不抛异常。

#include "io_image.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

enum class PointKind : std::uint8_t {
  Bool = 0,     // 1 bit（bitOffset 有效）
  UInt16 = 1,   // 2 B 小端
  Int16 = 2,    // 2 B 小端（补码）
  Float32 = 3,  // 4 B IEEE-754 小端
};

struct PointMapEntry {
  std::uint32_t tagId = 0;
  std::uint32_t byteOffset = 0;
  std::uint8_t bitOffset = 0;  // Bool 用，0..7
  PointKind kind = PointKind::Bool;
  bool input = true;
};

struct PointMap {
  std::vector<PointMapEntry> entries;
  std::uint32_t inputBytes = 0;
  std::uint32_t outputBytes = 0;
};

// 校验表与装配长度是否自洽；失败写 error。
bool ValidatePointMap(const PointMap& map, std::string* error);

// 按表解码一帧输入；成功时写 out[0..*n)，返回 true。
// 失败（长度不足/表非法）返回 false，*n=0。
bool DecodeInputs(const std::uint8_t* data, std::size_t len, const PointMap& map,
                  IoEntry* out, std::size_t capacity, std::size_t* n);

// 按表编码输出；缺少的 tagId 输出 0，多余的忽略。
bool EncodeOutputs(const IoEntry* in, std::size_t n, const PointMap& map,
                   std::uint8_t* data, std::size_t len);

// 便捷构造：位打包 DI/DO（每点 1 bit，从 byteOffset 起）。
void AddPackedBools(PointMap* map, bool input, std::uint32_t firstTagId,
                    std::uint32_t byteOffset, std::uint32_t bitCount);

// 便捷构造：连续 16 位通道。
void AddInt16Channels(PointMap* map, bool input, std::uint32_t firstTagId,
                      std::uint32_t byteOffset, std::uint32_t channelCount);

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_EIP_POINT_MAP_H
