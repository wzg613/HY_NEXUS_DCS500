// B 方案 M4-4：EipAdapter 的原始字节 + PointMap 模式。
#include "eip_adapter.h"
#include "eds_pointmap.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

class RawFake : public EipTransport {
 public:
  std::vector<std::uint8_t> rx;
  std::vector<std::uint8_t> lastTx;
  bool up = true;
  bool Connect() override { return true; }
  void Disconnect() override {}
  bool Open() override { return true; }
  bool Read(std::uint8_t* d, std::size_t n) override {
    if (!up || rx.size() < n) return false;
    std::memcpy(d, rx.data(), n);
    return true;
  }
  bool Write(const std::uint8_t* d, std::size_t n) override {
    lastTx.assign(d, d + n);
    return true;
  }
  bool Up() const override { return up; }
};

PointMap MakeMap() {
  EdsDevice d;
  d.assemblies.push_back(EdsAssembly{100, 18, EdsDirection::Input, "in"});
  d.assemblies.push_back(EdsAssembly{150, 18, EdsDirection::Output, "out"});
  PointMap m;
  std::string err;
  EXPECT_TRUE(BuildPointMapFromEds(d, PointLayout{}, &m, &err)) << err;
  return m;
}

TEST(Ctrl15, DecodesRawInputsThroughAdapter) {
  PointMap map = MakeMap();
  RawFake t;
  t.rx.assign(map.inputBytes, 0);
  t.rx[0] = 0x05;  // DI1, DI3
  std::int16_t ai = -7;
  std::memcpy(&t.rx[2], &ai, 2);

  EipAdapterConfig cfg;
  cfg.pointMap = &map;
  EipAdapter a(&t, cfg);
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  IoEntry in[24];
  std::size_t n = 0;
  ASSERT_TRUE(a.ReadInputs(in, 24, &n));
  ASSERT_EQ(n, 24u);
  EXPECT_EQ(in[0].type, PointType::Bool);
  EXPECT_EQ(in[0].value.i, 1);
  EXPECT_EQ(in[1].value.i, 0);
  EXPECT_EQ(in[2].value.i, 1);
  EXPECT_EQ(in[16].value.i, -7);
}

TEST(Ctrl15, EncodesRawOutputsThroughAdapter) {
  PointMap map = MakeMap();
  RawFake t;
  EipAdapterConfig cfg;
  cfg.pointMap = &map;
  EipAdapter a(&t, cfg);
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  IoEntry outs[2] = {MakeBool(1002, true, 0), MakeInt(1101, 300, 0)};
  ASSERT_TRUE(a.WriteOutputs(outs, 2));
  ASSERT_EQ(t.lastTx.size(), map.outputBytes);
  EXPECT_EQ(t.lastTx[0], 0x02);  // DO1002 -> bit1
  std::int16_t ao = 0;
  std::memcpy(&ao, &t.lastTx[2], 2);
  EXPECT_EQ(ao, 300);
}

TEST(Ctrl15, ShortRawFrameFailsRead) {
  PointMap map = MakeMap();
  RawFake t;
  t.rx.assign(4, 0);
  EipAdapterConfig cfg;
  cfg.pointMap = &map;
  EipAdapter a(&t, cfg);
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));
  IoEntry in[24];
  std::size_t n = 0;
  EXPECT_FALSE(a.ReadInputs(in, 24, &n));
  EXPECT_EQ(a.GetStats().readFailures, 1u);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
