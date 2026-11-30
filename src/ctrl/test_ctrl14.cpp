// B 方案 M4-4：EDS + 布局 → 点映射。
#include "eds_pointmap.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

EdsDevice Eds18() {
  EdsDevice d;
  d.vendorId = 1;
  d.productCode = 0x48;
  d.assemblies.push_back(EdsAssembly{100, 18, EdsDirection::Input, "Input Assembly"});
  d.assemblies.push_back(EdsAssembly{150, 18, EdsDirection::Output, "Output Assembly"});
  return d;
}

TEST(Ctrl14, Builds48PointMapFromEds) {
  PointMap map;
  std::string err;
  ASSERT_TRUE(BuildPointMapFromEds(Eds18(), PointLayout{}, &map, &err)) << err;
  EXPECT_EQ(map.inputBytes, 18u);
  EXPECT_EQ(map.outputBytes, 18u);

  std::size_t inCount = 0, outCount = 0;
  for (const auto& e : map.entries) (e.input ? inCount : outCount)++;
  EXPECT_EQ(inCount, 24u);   // 16DI + 8AI
  EXPECT_EQ(outCount, 24u);  // 16DO + 8AO
}

TEST(Ctrl14, MapRoundTripsThroughEdge) {
  PointMap map;
  std::string err;
  ASSERT_TRUE(BuildPointMapFromEds(Eds18(), PointLayout{}, &map, &err)) << err;

  std::vector<std::uint8_t> in(map.inputBytes, 0);
  in[0] = 0x03;  // DI1,DI2
  std::int16_t ai = 1234;
  std::memcpy(&in[2], &ai, 2);

  IoEntry entries[24];
  std::size_t n = 0;
  ASSERT_TRUE(DecodeInputs(in.data(), in.size(), map, entries, 24, &n));
  ASSERT_EQ(n, 24u);
  EXPECT_EQ(entries[0].value.i, 1);
  EXPECT_EQ(entries[1].value.i, 1);
  EXPECT_EQ(entries[2].value.i, 0);
  EXPECT_EQ(entries[16].value.i, 1234);
}

TEST(Ctrl14, RejectsEdsTooSmall) {
  EdsDevice d;
  d.assemblies.push_back(EdsAssembly{100, 8, EdsDirection::Input, "in"});
  d.assemblies.push_back(EdsAssembly{150, 18, EdsDirection::Output, "out"});
  PointMap map;
  std::string err;
  EXPECT_FALSE(BuildPointMapFromEds(d, PointLayout{}, &map, &err));
  EXPECT_NE(err.find("input bytes"), std::string::npos);
}

TEST(Ctrl14, CustomLayoutSmaller) {
  PointLayout l;
  l.diCount = 8;
  l.doCount = 8;
  l.aiCount = 0;
  l.aoCount = 0;
  l.aiByteOffset = 1;
  l.aoByteOffset = 1;

  EdsDevice d;
  d.assemblies.push_back(EdsAssembly{100, 2, EdsDirection::Input, "in"});
  d.assemblies.push_back(EdsAssembly{150, 2, EdsDirection::Output, "out"});

  PointMap map;
  std::string err;
  ASSERT_TRUE(BuildPointMapFromEds(d, l, &map, &err)) << err;
  EXPECT_EQ(map.inputBytes, 2u);
  EXPECT_EQ(map.outputBytes, 2u);
  std::size_t in = 0, out = 0;
  for (const auto& e : map.entries) (e.input ? in : out)++;
  EXPECT_EQ(in, 8u);
  EXPECT_EQ(out, 8u);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
