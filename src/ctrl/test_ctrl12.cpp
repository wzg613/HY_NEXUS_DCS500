// B 方案 M4-2：多连接聚合（每连接 ≤ 约 100 点，突破 511B 单连接上限）。
#include "multi_eip_adapter.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

class FakeT : public EipTransport {
 public:
  float base = 0;
  bool up = true;
  std::vector<float> lastOut;

  bool Connect() override { up = true; return true; }
  void Disconnect() override { up = false; }
  bool Open() override { return true; }
  bool Read(std::uint8_t* data, std::size_t len) override {
    if (!up) return false;
    for (std::size_t i = 0; i < len / sizeof(float); ++i) {
      const float v = base + static_cast<float>(i);
      std::memcpy(data + i * sizeof(float), &v, sizeof(float));
    }
    return true;
  }
  bool Write(const std::uint8_t* data, std::size_t len) override {
    lastOut.assign(len / sizeof(float), 0.0f);
    for (std::size_t i = 0; i < lastOut.size(); ++i) {
      std::memcpy(&lastOut[i], data + i * sizeof(float), sizeof(float));
    }
    return true;
  }
  bool Up() const override { return up; }
};

TEST(Ctrl12, ConcatenatesInputsAndSplitsOutputs) {
  FakeT a, b;
  a.base = 10;
  b.base = 20;
  MultiEipAdapter m({&a, &b}, {2, 2}, 500);
  ASSERT_EQ(m.ConnectionCount(), 2u);
  ASSERT_EQ(m.TotalInputPoints(), 4u);

  char err[64] = {0};
  ASSERT_TRUE(m.Connect(0, err, sizeof(err)));
  EXPECT_EQ(m.State(), BusState::Up);

  IoEntry in[4];
  std::size_t n = 0;
  ASSERT_TRUE(m.ReadInputs(in, 4, &n));
  ASSERT_EQ(n, 4u);
  EXPECT_DOUBLE_EQ(in[0].value.f, 10.0);
  EXPECT_DOUBLE_EQ(in[1].value.f, 11.0);
  EXPECT_DOUBLE_EQ(in[2].value.f, 20.0);
  EXPECT_DOUBLE_EQ(in[3].value.f, 21.0);

  IoEntry outs[4] = {MakeFloat(1, 1.0, 0), MakeFloat(2, 2.0, 0), MakeFloat(3, 3.0, 0),
                     MakeFloat(4, 4.0, 0)};
  ASSERT_TRUE(m.WriteOutputs(outs, 4));
  ASSERT_EQ(a.lastOut.size(), 2u);
  ASSERT_EQ(b.lastOut.size(), 2u);
  EXPECT_FLOAT_EQ(a.lastOut[0], 1.0f);
  EXPECT_FLOAT_EQ(b.lastOut[1], 4.0f);
}

TEST(Ctrl12, OneConnectionDownMarksSegmentBad) {
  FakeT a, b;
  a.base = 1;
  b.base = 2;
  MultiEipAdapter m({&a, &b}, {2, 2}, 500);
  char err[64] = {0};
  ASSERT_TRUE(m.Connect(0, err, sizeof(err)));

  b.up = false;
  m.Poll(0);
  EXPECT_EQ(m.State(), BusState::Reconnecting);

  IoEntry in[4];
  std::size_t n = 0;
  ASSERT_TRUE(m.ReadInputs(in, 4, &n));
  ASSERT_EQ(n, 4u);
  EXPECT_EQ(in[0].quality, Quality::Good);
  EXPECT_EQ(in[2].quality, Quality::Bad);
  EXPECT_EQ(in[2].reason, Reason::CommError);
}

TEST(Ctrl12, AllDownIsNotConnected) {
  FakeT a;
  MultiEipAdapter m({&a}, {2}, 500);
  a.up = false;
  a.Disconnect();
  char err[64] = {0};
  // Connect 仍会尝试（FakeT Connect 返回 true），这里只验证空/失败路径。
  m.Connect(0, err, sizeof(err));
  a.up = false;
  m.Poll(0);
  EXPECT_NE(m.State(), BusState::Up);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
