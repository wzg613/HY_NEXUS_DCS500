// B 方案 M4-2：EDS 装配 → 槽表 → 适配器点数。
#include "eds_parser.h"
#include "eds_slots.h"

#include <gtest/gtest.h>

#include <string>

namespace nexus {
namespace ctrl {
namespace {

EdsDevice Sample() {
  EdsDevice d;
  d.vendorId = 1;
  d.productCode = 0x31;
  d.assemblies.push_back(EdsAssembly{100, 32, EdsDirection::Input, "Input Assembly"});
  d.assemblies.push_back(EdsAssembly{150, 32, EdsDirection::Output, "Output Assembly"});
  d.assemblies.push_back(EdsAssembly{151, 10, EdsDirection::Config, "Config Assembly"});
  return d;
}

TEST(Ctrl09, BuildsInputAndOutputSlots) {
  EdsSlotTable t;
  std::string err;
  ASSERT_TRUE(BuildSlotTable(Sample(), &t, &err)) << err;
  ASSERT_EQ(t.slots.size(), 2u);

  EXPECT_TRUE(t.slots[0].input);
  EXPECT_EQ(t.slots[0].tagId, 1u);
  EXPECT_EQ(t.slots[0].instance, 100u);
  EXPECT_EQ(t.slots[0].bytes, 32u);
  EXPECT_EQ(t.slots[0].byteOffset, 0u);

  EXPECT_FALSE(t.slots[1].input);
  EXPECT_EQ(t.slots[1].tagId, 10001u);
  EXPECT_EQ(t.slots[1].instance, 150u);
  EXPECT_EQ(t.slots[1].byteOffset, 0u);

  EXPECT_EQ(t.inputBytes, 32u);
  EXPECT_EQ(t.outputBytes, 32u);
  EXPECT_EQ(t.configBytes, 10u);
}

TEST(Ctrl09, MultipleAssembliesArePackedByInstance) {
  EdsDevice d;
  d.assemblies.push_back(EdsAssembly{120, 8, EdsDirection::Input, "In B"});
  d.assemblies.push_back(EdsAssembly{110, 4, EdsDirection::Input, "In A"});
  d.assemblies.push_back(EdsAssembly{160, 4, EdsDirection::Output, "Out"});

  EdsSlotTable t;
  std::string err;
  ASSERT_TRUE(BuildSlotTable(d, &t, &err)) << err;
  ASSERT_EQ(t.slots.size(), 3u);
  EXPECT_EQ(t.slots[0].instance, 110u);
  EXPECT_EQ(t.slots[0].tagId, 1u);
  EXPECT_EQ(t.slots[1].instance, 120u);
  EXPECT_EQ(t.slots[1].byteOffset, 4u);
  EXPECT_EQ(t.slots[1].tagId, 2u);
  EXPECT_EQ(t.slots[2].tagId, 10001u);
  EXPECT_EQ(t.inputBytes, 12u);
}

TEST(Ctrl09, RejectsUnknownOrZeroSize) {
  EdsDevice zero;
  zero.assemblies.push_back(EdsAssembly{100, 0, EdsDirection::Input, "bad"});
  EdsSlotTable t;
  std::string err;
  EXPECT_FALSE(BuildSlotTable(zero, &t, &err));
  EXPECT_NE(err.find("zero size"), std::string::npos);

  EdsDevice unknown;
  unknown.assemblies.push_back(EdsAssembly{100, 4, EdsDirection::Unknown, "?"});
  EXPECT_FALSE(BuildSlotTable(unknown, &t, &err));
  EXPECT_NE(err.find("unknown direction"), std::string::npos);
}

TEST(Ctrl09, AdapterPointsFromTable) {
  EdsSlotTable t;
  std::string err;
  ASSERT_TRUE(BuildSlotTable(Sample(), &t, &err)) << err;
  std::uint32_t in = 0, out = 0;
  ASSERT_TRUE(EditsToAdapterPoints(t, &in, &out, &err)) << err;
  EXPECT_EQ(in, 8u);
  EXPECT_EQ(out, 8u);

  t.inputBytes = 6;  // 非 4 的倍数
  EXPECT_FALSE(EditsToAdapterPoints(t, &in, &out, &err));
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
