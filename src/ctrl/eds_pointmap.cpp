#include "eds_pointmap.h"

#include <algorithm>

namespace nexus {
namespace ctrl {

std::uint32_t EdsBytes(const EdsDevice& device, bool input) {
  std::uint32_t total = 0;
  for (const auto& a : device.assemblies) {
    if (input && a.direction == EdsDirection::Input) total += a.sizeBytes;
    if (!input && a.direction == EdsDirection::Output) total += a.sizeBytes;
  }
  return total;
}

bool BuildPointMapFromEds(const EdsDevice& device, const PointLayout& layout,
                          PointMap* out, std::string* error) {
  if (out == nullptr) return false;
  *out = PointMap{};

  const std::uint32_t diBytes = (layout.diCount + 7) / 8;
  const std::uint32_t doBytes = (layout.doCount + 7) / 8;
  const std::uint32_t aiBytes = layout.aiCount * 2;
  const std::uint32_t aoBytes = layout.aoCount * 2;

  const std::uint32_t needIn = std::max(layout.diByteOffset + diBytes,
                                        layout.aiByteOffset + aiBytes);
  const std::uint32_t needOut = std::max(layout.doByteOffset + doBytes,
                                         layout.aoByteOffset + aoBytes);
  const std::uint32_t haveIn = EdsBytes(device, true);
  const std::uint32_t haveOut = EdsBytes(device, false);

  if (haveIn < needIn) {
    if (error != nullptr) {
      *error = "EDS input bytes " + std::to_string(haveIn) + " < layout needs " +
               std::to_string(needIn);
    }
    return false;
  }
  if (haveOut < needOut) {
    if (error != nullptr) {
      *error = "EDS output bytes " + std::to_string(haveOut) + " < layout needs " +
               std::to_string(needOut);
    }
    return false;
  }

  if (layout.diCount > 0) {
    AddPackedBools(out, true, 1, layout.diByteOffset, layout.diCount);
  }
  if (layout.aiCount > 0) {
    AddInt16Channels(out, true, 101, layout.aiByteOffset, layout.aiCount);
  }
  if (layout.doCount > 0) {
    AddPackedBools(out, false, 1001, layout.doByteOffset, layout.doCount);
  }
  if (layout.aoCount > 0) {
    AddInt16Channels(out, false, 1101, layout.aoByteOffset, layout.aoCount);
  }

  // 用 EDS 总字节数收敛，避免映射越界。
  out->inputBytes = haveIn;
  out->outputBytes = haveOut;
  if (!ValidatePointMap(*out, error)) return false;
  return true;
}

}  // namespace ctrl
}  // namespace nexus
