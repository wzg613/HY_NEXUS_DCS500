// B 方案 M4-2：EDS 解析用例。
#include "eds_parser.h"

#include <gtest/gtest.h>

#include <string>

namespace nexus {
namespace ctrl {
namespace {

const char* kEds = R"EDS(
# OpENer sample (excerpt)
[Device]
Vendor = 1
ProductCode = 0x31
ProductName = "OpENer, Sample"

[Assembly]
Assem100 =
  "Input Assembly",
  "",
  32,
  0x0000;
Assem150 =
  "Output Assembly",
  "",
  32,
  0x0001;
Assem151 =
  "Config Assembly",
  "",
  10;
)EDS";

TEST(Ctrl08, ParsesIdentityAndAssemblies) {
  EdsDevice dev;
  std::string err;
  ASSERT_TRUE(ParseEds(kEds, &dev, &err)) << err;
  EXPECT_EQ(dev.vendorId, 1u);
  EXPECT_EQ(dev.productCode, 0x31u);
  EXPECT_EQ(dev.productName, "OpENer, Sample");
  ASSERT_EQ(dev.assemblies.size(), 3u);

  EXPECT_EQ(dev.assemblies[0].instance, 100u);
  EXPECT_EQ(dev.assemblies[0].sizeBytes, 32u);
  EXPECT_EQ(dev.assemblies[0].direction, EdsDirection::Input);

  EXPECT_EQ(dev.assemblies[1].instance, 150u);
  EXPECT_EQ(dev.assemblies[1].direction, EdsDirection::Output);

  EXPECT_EQ(dev.assemblies[2].instance, 151u);
  EXPECT_EQ(dev.assemblies[2].sizeBytes, 10u);
  EXPECT_EQ(dev.assemblies[2].direction, EdsDirection::Config);
}

TEST(Ctrl08, InstanceKeyParsing) {
  EXPECT_EQ(EdsInstanceFromKey("Assem100"), 100u);
  EXPECT_EQ(EdsInstanceFromKey("ASSEM151"), 151u);
  EXPECT_EQ(EdsInstanceFromKey("Assem"), 0u);
  EXPECT_EQ(EdsInstanceFromKey(""), 0u);
}

TEST(Ctrl08, RejectsStatementWithoutEquals) {
  EdsDevice dev;
  std::string err;
  EXPECT_FALSE(ParseEds("[Device]\nVendor 1;\n", &dev, &err));
  EXPECT_NE(err.find("line 2"), std::string::npos);
}

TEST(Ctrl08, DirectionFromName) {
  EXPECT_STREQ(ToString(EdsDirection::Input), "input");
  EXPECT_STREQ(ToString(EdsDirection::Output), "output");
  EXPECT_STREQ(ToString(EdsDirection::Config), "config");
  EXPECT_STREQ(ToString(EdsDirection::Unknown), "unknown");
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
