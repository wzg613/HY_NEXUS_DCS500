#include "eds_slots.h"

#include <algorithm>

namespace nexus {
namespace ctrl {

bool BuildSlotTable(const EdsDevice& device, EdsSlotTable* out, std::string* error) {
  if (out == nullptr) return false;
  *out = EdsSlotTable{};

  std::vector<EdsAssembly> inputs;
  std::vector<EdsAssembly> outputs;
  for (const auto& a : device.assemblies) {
    if (a.sizeBytes == 0) {
      if (error != nullptr) {
        *error = "assembly " + std::to_string(a.instance) + " has zero size";
      }
      return false;
    }
    switch (a.direction) {
      case EdsDirection::Input: inputs.push_back(a); break;
      case EdsDirection::Output: outputs.push_back(a); break;
      case EdsDirection::Config: out->configBytes += a.sizeBytes; break;
      case EdsDirection::Unknown:
        if (error != nullptr) {
          *error = "assembly " + std::to_string(a.instance) + " has unknown direction";
        }
        return false;
    }
  }

  auto byInstance = [](const EdsAssembly& a, const EdsAssembly& b) {
    return a.instance < b.instance;
  };
  std::sort(inputs.begin(), inputs.end(), byInstance);
  std::sort(outputs.begin(), outputs.end(), byInstance);

  std::uint32_t offset = 0;
  for (std::size_t i = 0; i < inputs.size(); ++i) {
    EdsSlot s;
    s.tagId = static_cast<std::uint32_t>(i + 1);
    s.instance = inputs[i].instance;
    s.byteOffset = offset;
    s.bytes = inputs[i].sizeBytes;
    s.input = true;
    out->slots.push_back(s);
    offset += s.bytes;
  }
  out->inputBytes = offset;

  offset = 0;
  for (std::size_t i = 0; i < outputs.size(); ++i) {
    EdsSlot s;
    s.tagId = static_cast<std::uint32_t>(10001 + i);
    s.instance = outputs[i].instance;
    s.byteOffset = offset;
    s.bytes = outputs[i].sizeBytes;
    s.input = false;
    out->slots.push_back(s);
    offset += s.bytes;
  }
  out->outputBytes = offset;

  if (out->slots.empty()) {
    if (error != nullptr) *error = "no input/output assemblies";
    return false;
  }
  return true;
}

bool EditsToAdapterPoints(const EdsSlotTable& table, std::uint32_t* inputPoints,
                          std::uint32_t* outputPoints, std::string* error) {
  if (inputPoints == nullptr || outputPoints == nullptr) return false;
  if (table.inputBytes % 4 != 0 || table.outputBytes % 4 != 0) {
    if (error != nullptr) {
      *error = "assembly bytes not multiple of 4 (in=" + std::to_string(table.inputBytes) +
               " out=" + std::to_string(table.outputBytes) + ")";
    }
    return false;
  }
  *inputPoints = table.inputBytes / 4;
  *outputPoints = table.outputBytes / 4;
  return true;
}

}  // namespace ctrl
}  // namespace nexus
