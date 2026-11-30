// B 方案 M4-4：装配字节 ↔ IoEntry 点映射（位打包 DI/DO、16 位 AI/AO）。
#include "eip_point_map.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

// 本次硬件：16DI（2B 位打包）+ 8AI（16B int16）+ 16DO + 8AO。
PointMap Build48() {
  PointMap m;
  AddPackedBools(&m, true, 1, 0, 16);      // DI 1..16 @ byte0..1
  AddInt16Channels(&m, true, 101, 2, 8);   // AI 101..108 @ byte2..17
  AddPackedBools(&m, false, 1001, 0, 16);  // DO 1001..1016 @ byte0..1
  AddInt16Channels(&m, false, 1101, 2, 8); // AO 1101..1108 @ byte2..17
  return m;
}

TEST(Ctrl13, ValidatesMap) {
  PointMap m = Build48();
  std::string err;
  EXPECT_TRUE(ValidatePointMap(m, &err)) << err;
  EXPECT_EQ(m.inputBytes, 18u);
  EXPECT_EQ(m.outputBytes, 18u);

  PointMap bad = Build48();
  bad.entries[0].bitOffset = 9;
  EXPECT_FALSE(ValidatePointMap(bad, &err));

  PointMap bad2;
  bad2.inputBytes = 2;
  bad2.entries.push_back(PointMapEntry{1, 2, 0, PointKind::Int16, true});
  EXPECT_FALSE(ValidatePointMap(bad2, &err));
}

TEST(Ctrl13, DecodesPackedBoolsAndInt16) {
  PointMap m = Build48();
  std::vector<std::uint8_t> data(m.inputBytes, 0);
  data[0] = 0x81;  // bit0=1, bit7=1 -> DI1, DI8
  data[1] = 0x01;  // bit8 -> DI9
  const std::int16_t ai[8] = {0, 1, -1, 100, -100, 32767, -32768, 1234};
  for (int i = 0; i < 8; ++i) {
    std::memcpy(&data[2 + i * 2], &ai[i], 2);
  }

  IoEntry out[24];
  std::size_t n = 0;
  ASSERT_TRUE(DecodeInputs(data.data(), data.size(), m, out, 24, &n));
  ASSERT_EQ(n, 24u);

  EXPECT_EQ(out[0].type, PointType::Bool);
  EXPECT_EQ(out[0].value.i, 1);
  EXPECT_EQ(out[1].value.i, 0);
  EXPECT_EQ(out[7].value.i, 1);
  EXPECT_EQ(out[8].value.i, 1);

  EXPECT_EQ(out[16].type, PointType::Int);   // AI 101
  EXPECT_EQ(out[16].value.i, 0);
  EXPECT_EQ(out[18].value.i, -1);            // AI 103
  EXPECT_EQ(out[21].value.i, 32767);
  EXPECT_EQ(out[22].value.i, -32768);
  EXPECT_EQ(out[23].value.i, 1234);
}

TEST(Ctrl13, EncodesOutputsAndZeroFills) {
  PointMap m = Build48();
  std::vector<std::uint8_t> data(m.outputBytes, 0xAA);

  IoEntry outs[3] = {MakeBool(1001, true, 0), MakeBool(1010, true, 0), MakeInt(1103, -2, 0)};
  ASSERT_TRUE(EncodeOutputs(outs, 3, m, data.data(), data.size()));

  EXPECT_EQ(data[0] & 0x01, 0x01);            // DO1001
  EXPECT_EQ(data[1] & 0x02, 0x02);            // DO1010 -> bit1 of byte1
  EXPECT_EQ(data[2] & 0x01, 0x00);            // 未写 DO1009
  std::int16_t ao = 0;
  std::memcpy(&ao, &data[2 + 2 * 2], 2);      // AO1103
  EXPECT_EQ(ao, -2);
}

TEST(Ctrl13, RejectsShortBuffers) {
  PointMap m = Build48();
  std::uint8_t small[4] = {0};
  IoEntry out[24];
  std::size_t n = 0;
  EXPECT_FALSE(DecodeInputs(small, sizeof(small), m, out, 24, &n));
  EXPECT_EQ(n, 0u);

  IoEntry outs[1] = {MakeBool(1001, true, 0)};
  EXPECT_FALSE(EncodeOutputs(outs, 1, m, small, sizeof(small)));
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
