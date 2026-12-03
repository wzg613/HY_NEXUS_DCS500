#include "program_package.h"

#include <cstring>

namespace nexus {
namespace ctrl {
namespace stc {
namespace {

void Put16(std::uint8_t* p, std::uint16_t v) {
  p[0] = static_cast<std::uint8_t>(v & 0xFF);
  p[1] = static_cast<std::uint8_t>(v >> 8);
}
void Put32(std::uint8_t* p, std::uint32_t v) {
  p[0] = static_cast<std::uint8_t>(v & 0xFF);
  p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
  p[2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
  p[3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
}
std::uint16_t Get16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}
std::uint32_t Get32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

}  // namespace

std::uint32_t Crc32(const std::uint8_t* data, std::size_t size) noexcept {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

bool SerializeProgram(const StProgram& program, std::vector<std::uint8_t>* out,
                      std::string* error) {
  if (out == nullptr) return false;
  if (program.code.empty() || program.code.size() > 1024 ||
      program.inputCount > 64 || program.outputCount > 64) {
    if (error != nullptr) *error = "E_PACKAGE: program exceeds limits";
    return false;
  }
  std::vector<std::uint8_t> varTable;
  if (!program.vars.empty()) {
    varTable.push_back(static_cast<std::uint8_t>(program.vars.size() & 0xFF));
    varTable.push_back(static_cast<std::uint8_t>((program.vars.size() >> 8) & 0xFF));
    for (const auto& v : program.vars) {
      const std::string name = v.name;
      varTable.push_back(static_cast<std::uint8_t>(name.size() > 255 ? 255 : name.size()));
      varTable.insert(varTable.end(), name.begin(), name.begin() + (name.size() > 255 ? 255 : name.size()));
      varTable.push_back(static_cast<std::uint8_t>(v.type));
      varTable.push_back(v.input ? 0 : (v.local ? 2 : 1));
      varTable.push_back(static_cast<std::uint8_t>(v.index & 0xFF));
      varTable.push_back(static_cast<std::uint8_t>((v.index >> 8) & 0xFF));
    }
  }
  const std::size_t retainBytes = program.retainMask.empty() ? 0 : (program.localCount + 7) / 8;
  const std::size_t maskBytes = varTable.empty() ? retainBytes : (program.localCount + 7) / 8;
  const std::uint16_t version = varTable.empty() ? (retainBytes > 0 ? 2 : kPackageVersion) : 3;
  std::vector<std::uint8_t> zeroMask;
  const std::vector<std::uint8_t>* maskData = &program.retainMask;
  if (maskBytes > program.retainMask.size()) {
    zeroMask.assign(maskBytes, 0);
    for (std::size_t i = 0; i < program.retainMask.size(); ++i) zeroMask[i] = program.retainMask[i];
    maskData = &zeroMask;
  }
  const std::size_t payload = program.code.size() * sizeof(Instr) + maskBytes + varTable.size();
  out->assign(kPackageHeaderSize + payload, 0);
  std::memcpy(out->data(), "NSB1", 4);
  Put16(out->data() + 4, version);
  Put16(out->data() + 6, static_cast<std::uint16_t>(program.localCount));
  Put32(out->data() + 8, program.inputCount);
  Put32(out->data() + 12, program.outputCount);
  Put32(out->data() + 16, static_cast<std::uint32_t>(program.code.size()));
  Put32(out->data() + 20, static_cast<std::uint32_t>(payload));
  std::memcpy(out->data() + kPackageHeaderSize, program.code.data(), program.code.size() * sizeof(Instr));
  if (maskBytes > 0) {
    std::memcpy(out->data() + kPackageHeaderSize + program.code.size() * sizeof(Instr),
                maskData->data(), maskBytes);
  }
  if (!varTable.empty()) {
    std::memcpy(out->data() + kPackageHeaderSize + program.code.size() * sizeof(Instr) + maskBytes,
                varTable.data(), varTable.size());
  }
  Put32(out->data() + 24, Crc32(out->data() + kPackageHeaderSize, payload));
  return true;
}

bool ParseProgramPackage(const std::uint8_t* data, std::size_t size, StProgram* out,
                         std::string* error) {
  if (out == nullptr) return false;
  *out = StProgram{};
  if (data == nullptr || size < kPackageHeaderSize) {
    if (error != nullptr) *error = "E_PACKAGE: too small";
    return false;
  }
  if (std::memcmp(data, "NSB1", 4) != 0) {
    if (error != nullptr) *error = "E_PACKAGE: bad magic";
    return false;
  }
  const std::uint16_t version = Get16(data + 4);
  if (version != 1 && version != 2 && version != 3) {
    if (error != nullptr) *error = "E_PACKAGE: unsupported version";
    return false;
  }
  const std::uint32_t inputCount = Get32(data + 8);
  const std::uint32_t outputCount = Get32(data + 12);
  const std::uint32_t instrCount = Get32(data + 16);
  const std::uint32_t payloadBytes = Get32(data + 20);
  const std::uint32_t localCount = Get16(data + 6);
  if (localCount > 64) {
    if (error != nullptr) *error = "E_PACKAGE: localCount out of range";
    return false;
  }
  if (inputCount > 64 || outputCount > 64 || instrCount == 0 || instrCount > 1024) {
    if (error != nullptr) *error = "E_PACKAGE: count out of range";
    return false;
  }
  const std::size_t maskBytes = version >= 2 ? (localCount + 7) / 8 : 0;
  if (payloadBytes < instrCount * sizeof(Instr) + maskBytes) {
    if (error != nullptr) *error = "E_PACKAGE: payload size mismatch";
    return false;
  }
  if (size != kPackageHeaderSize + payloadBytes) {
    if (error != nullptr) *error = "E_PACKAGE: truncated or trailing bytes";
    return false;
  }
  const std::uint8_t* payload = data + kPackageHeaderSize;
  if (Crc32(payload, payloadBytes) != Get32(data + 24)) {
    if (error != nullptr) *error = "E_PACKAGE: crc mismatch";
    return false;
  }
  out->code.resize(instrCount);
  std::memcpy(out->code.data(), payload, instrCount * sizeof(Instr));
  if (maskBytes > 0) {
    out->retainMask.assign(payload + instrCount * sizeof(Instr), payload + instrCount * sizeof(Instr) + maskBytes);
  }
  if (version == 3) {
    const std::uint8_t* vp = payload + instrCount * sizeof(Instr) + maskBytes;
    const std::uint8_t* vend = payload + payloadBytes;
    if (vp + 2 > vend) { if (error != nullptr) *error = "E_PACKAGE: truncated vars"; return false; }
    const std::uint16_t n = Get16(vp); vp += 2;
    for (std::uint16_t i = 0; i < n; ++i) {
      if (vp >= vend) { if (error != nullptr) *error = "E_PACKAGE: truncated var"; return false; }
      const std::uint8_t nlen = *vp++;
      if (vp + nlen + 4 > vend) { if (error != nullptr) *error = "E_PACKAGE: truncated var"; return false; }
      StVar v;
      v.name.assign(reinterpret_cast<const char*>(vp), nlen); vp += nlen;
      v.type = static_cast<VarType>(*vp++);
      const std::uint8_t scope = *vp++;
      v.input = scope == 0; v.local = scope == 2;
      v.index = Get16(vp); vp += 2;
      out->vars.push_back(v);
    }
    if (vp != vend) { if (error != nullptr) *error = "E_PACKAGE: trailing vars"; return false; }
  }
  out->inputCount = inputCount;
  out->outputCount = outputCount;
  out->localCount = localCount;
  if (out->code.back().op != Op::Halt) {
    if (error != nullptr) *error = "E_PACKAGE: missing Halt";
    return false;
  }
  return true;
}

}  // namespace stc
}  // namespace ctrl
}  // namespace nexus
