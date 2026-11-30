#include "eip_point_map.h"

#include <algorithm>
#include <cstring>

namespace nexus {
namespace ctrl {
namespace {

std::uint16_t ReadU16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}

void WriteU16(std::uint8_t* p, std::uint16_t v) {
  p[0] = static_cast<std::uint8_t>(v & 0xFF);
  p[1] = static_cast<std::uint8_t>(v >> 8);
}

std::uint32_t ReadU32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

void WriteU32(std::uint8_t* p, std::uint32_t v) {
  p[0] = static_cast<std::uint8_t>(v & 0xFF);
  p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
  p[2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
  p[3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
}

}  // namespace

bool ValidatePointMap(const PointMap& map, std::string* error) {
  for (const auto& e : map.entries) {
    if (e.tagId == 0) {
      if (error != nullptr) *error = "point map: tagId 0";
      return false;
    }
    if (e.kind == PointKind::Bool) {
      if (e.bitOffset > 7) {
        if (error != nullptr) *error = "point map: bitOffset > 7";
        return false;
      }
      const std::uint32_t limit = e.input ? map.inputBytes : map.outputBytes;
      if (e.byteOffset >= limit) {
        if (error != nullptr) *error = "point map: bool offset out of range";
        return false;
      }
    } else {
      const std::uint32_t size = (e.kind == PointKind::Float32) ? 4u : 2u;
      const std::uint32_t limit = e.input ? map.inputBytes : map.outputBytes;
      if (e.byteOffset + size > limit) {
        if (error != nullptr) *error = "point map: value offset out of range";
        return false;
      }
    }
  }
  return true;
}

bool DecodeInputs(const std::uint8_t* data, std::size_t len, const PointMap& map,
                  IoEntry* out, std::size_t capacity, std::size_t* n) {
  if (n != nullptr) *n = 0;
  if (data == nullptr || out == nullptr || n == nullptr) return false;
  if (len < map.inputBytes) return false;

  std::size_t count = 0;
  for (const auto& e : map.entries) {
    if (!e.input) continue;
    if (count >= capacity) return false;
    IoEntry entry{};
    switch (e.kind) {
      case PointKind::Bool: {
        const bool bit = (data[e.byteOffset] >> e.bitOffset) & 0x01;
        entry = MakeBool(e.tagId, bit, 0);
        break;
      }
      case PointKind::UInt16:
        entry = MakeInt(e.tagId, static_cast<std::int64_t>(ReadU16(data + e.byteOffset)), 0);
        break;
      case PointKind::Int16:
        entry = MakeInt(e.tagId,
                        static_cast<std::int64_t>(
                            static_cast<std::int16_t>(ReadU16(data + e.byteOffset))),
                        0);
        break;
      case PointKind::Float32: {
        const std::uint32_t raw = ReadU32(data + e.byteOffset);
        float f = 0.0f;
        std::memcpy(&f, &raw, sizeof(f));
        entry = MakeFloat(e.tagId, static_cast<double>(f), 0);
        break;
      }
    }
    out[count++] = entry;
  }
  *n = count;
  return true;
}

bool EncodeOutputs(const IoEntry* in, std::size_t n, const PointMap& map,
                   std::uint8_t* data, std::size_t len) {
  if (data == nullptr) return false;
  if (len < map.outputBytes) return false;
  std::memset(data, 0, map.outputBytes);

  for (const auto& e : map.entries) {
    if (e.input) continue;
    const IoEntry* src = nullptr;
    for (std::size_t i = 0; i < n; ++i) {
      if (in[i].tagId == e.tagId) {
        src = &in[i];
        break;
      }
    }
    const double value = (src != nullptr) ? (src->type == PointType::Float ? src->value.f
                                                                         : static_cast<double>(src->value.i))
                                          : 0.0;
    switch (e.kind) {
      case PointKind::Bool: {
        const bool bit = value != 0.0;
        const std::uint8_t mask = static_cast<std::uint8_t>(1u << e.bitOffset);
        if (bit) data[e.byteOffset] = static_cast<std::uint8_t>(data[e.byteOffset] | mask);
        else data[e.byteOffset] = static_cast<std::uint8_t>(data[e.byteOffset] & ~mask);
        break;
      }
      case PointKind::UInt16:
        WriteU16(data + e.byteOffset, static_cast<std::uint16_t>(static_cast<std::int64_t>(value)));
        break;
      case PointKind::Int16:
        WriteU16(data + e.byteOffset, static_cast<std::uint16_t>(static_cast<std::int16_t>(value)));
        break;
      case PointKind::Float32: {
        const float f = static_cast<float>(value);
        std::uint32_t raw = 0;
        std::memcpy(&raw, &f, sizeof(raw));
        WriteU32(data + e.byteOffset, raw);
        break;
      }
    }
  }
  return true;
}

void AddPackedBools(PointMap* map, bool input, std::uint32_t firstTagId,
                    std::uint32_t byteOffset, std::uint32_t bitCount) {
  if (map == nullptr) return;
  for (std::uint32_t i = 0; i < bitCount; ++i) {
    PointMapEntry e;
    e.tagId = firstTagId + i;
    e.kind = PointKind::Bool;
    e.input = input;
    e.byteOffset = byteOffset + i / 8;
    e.bitOffset = static_cast<std::uint8_t>(i % 8);
    map->entries.push_back(e);
  }
  const std::uint32_t bytes = (bitCount + 7) / 8;
  if (input) map->inputBytes = std::max(map->inputBytes, byteOffset + bytes);
  else map->outputBytes = std::max(map->outputBytes, byteOffset + bytes);
}

void AddInt16Channels(PointMap* map, bool input, std::uint32_t firstTagId,
                      std::uint32_t byteOffset, std::uint32_t channelCount) {
  if (map == nullptr) return;
  for (std::uint32_t i = 0; i < channelCount; ++i) {
    PointMapEntry e;
    e.tagId = firstTagId + i;
    e.kind = PointKind::Int16;
    e.input = input;
    e.byteOffset = byteOffset + i * 2;
    e.bitOffset = 0;
    map->entries.push_back(e);
  }
  if (input) map->inputBytes = std::max(map->inputBytes, byteOffset + channelCount * 2);
  else map->outputBytes = std::max(map->outputBytes, byteOffset + channelCount * 2);
}

}  // namespace ctrl
}  // namespace nexus
