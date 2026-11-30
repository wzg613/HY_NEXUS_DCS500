#ifndef NEXUS_CTRL_EDS_PARSER_H
#define NEXUS_CTRL_EDS_PARSER_H

// B 方案（DCS-lite）M4-2：EDS（EtherNet/IP 设备描述）最小解析器。
//
// 只解决“点位表生成”真正需要的三件事：
//   · 设备身份（Vendor / ProductCode / Revision）；
//   · [Assembly] 里每个装配的实例号、字节数、方向（输入/输出/配置）；
//   · 原始键值表（[Connection Manager] 等参数留给适配层解释）。
//
// EDS 是 INI 风格文本；本解析器处理：
//   · 段头 [Section]；
//   · 以 ';' 结束的多行条目；
//   · 引号内的逗号不切分；
//   · 忽略空行与 '#' 注释。
// 不做：EDS 版本/设备类型全集、扩展段、参数默认值语义。

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

enum class EdsDirection : std::uint8_t { Unknown = 0, Input, Output, Config };

struct EdsAssembly {
  std::uint32_t instance = 0;
  std::uint32_t sizeBytes = 0;
  EdsDirection direction = EdsDirection::Unknown;
  std::string name;
};

struct EdsDevice {
  std::uint32_t vendorId = 0;
  std::uint32_t productCode = 0;
  std::string productName;
  std::vector<EdsAssembly> assemblies;
};

// 解析整份 EDS 文本；失败返回 false 并写 error（含行号）。
bool ParseEds(const std::string& text, EdsDevice* out, std::string* error);

// 从“Ax 型”段（Assem100）里取实例号；非法返回 0。
std::uint32_t EdsInstanceFromKey(const std::string& key);

const char* ToString(EdsDirection direction) noexcept;

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_EDS_PARSER_H
