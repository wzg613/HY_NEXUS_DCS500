// B 方案 M4：EipAdapter 状态机与映射用例（无网络，假 transport）。
#include "eip_adapter.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

class FakeTransport : public EipTransport {
 public:
  bool connectOk = true;
  bool openOk = true;
  bool up = true;
  bool readOk = true;
  bool writeOk = true;
  int connects = 0;
  int disconnects = 0;
  int reads = 0;
  int writes = 0;
  std::vector<std::uint8_t> rx;
  std::vector<std::uint8_t> lastTx;

  bool Connect() override { ++connects; up = connectOk; return connectOk; }
  void Disconnect() override { ++disconnects; up = false; }
  bool Open() override { return openOk; }
  bool Read(std::uint8_t* data, std::size_t len) override {
    if (!readOk || rx.size() < len) return false;
    ++reads;
    std::memcpy(data, rx.data(), len);
    return true;
  }
  bool Write(const std::uint8_t* data, std::size_t len) override {
    if (!writeOk) return false;
    ++writes;
    lastTx.assign(data, data + len);
    return true;
  }
  bool Up() const override { return up; }
  bool Healthy() const override { return healthy; }
  bool healthy = true;
};

EipAdapterConfig Cfg() {
  EipAdapterConfig c;
  c.inputPoints = 4;
  c.outputPoints = 2;
  c.reconnectMs = 500;
  return c;
}

TEST(Ctrl07, InitRejectsMissingTransportOrZeroPoints) {
  EipAdapter bad(nullptr, Cfg());
  char err[64] = {0};
  EXPECT_FALSE(bad.Connect(0, err, sizeof(err)));

  FakeTransport t;
  EipAdapterConfig c = Cfg();
  c.inputPoints = 0;
  EipAdapter zero(&t, c);
  EXPECT_FALSE(zero.Connect(0, err, sizeof(err)));
}

TEST(Ctrl07, ConnectThenReadMapsFloats) {
  FakeTransport t;
  t.rx.assign(4 * sizeof(float), 0);
  const float values[4] = {1.5f, -2.0f, 3.25f, 0.0f};
  std::memcpy(t.rx.data(), values, sizeof(values));

  EipAdapter a(&t, Cfg());
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));
  EXPECT_EQ(a.State(), BusState::Up);
  EXPECT_EQ(a.GetStats().connects, 1u);

  IoEntry out[4];
  std::size_t n = 0;
  ASSERT_TRUE(a.ReadInputs(out, 4, &n));
  ASSERT_EQ(n, 4u);
  EXPECT_FLOAT_EQ(static_cast<float>(out[0].value.f), 1.5f);
  EXPECT_FLOAT_EQ(static_cast<float>(out[2].value.f), 3.25f);
  EXPECT_EQ(out[0].quality, Quality::Good);
}

TEST(Ctrl07, WriteOutputsPacksFloats) {
  FakeTransport t;
  EipAdapter a(&t, Cfg());
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  IoEntry outs[2] = {MakeFloat(1, 7.5, 0), MakeInt(2, 3, 0)};
  ASSERT_TRUE(a.WriteOutputs(outs, 2));
  ASSERT_EQ(t.lastTx.size(), 2 * sizeof(float));
  float v0 = 0, v1 = 0;
  std::memcpy(&v0, t.lastTx.data(), sizeof(float));
  std::memcpy(&v1, t.lastTx.data() + sizeof(float), sizeof(float));
  EXPECT_FLOAT_EQ(v0, 7.5f);
  EXPECT_FLOAT_EQ(v1, 3.0f);
}

TEST(Ctrl07, LinkLossTriggersReconnectAfterBackoff) {
  FakeTransport t;
  EipAdapter a(&t, Cfg());
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  t.up = false;
  a.Poll(100);
  EXPECT_EQ(a.State(), BusState::Reconnecting);
  EXPECT_EQ(a.GetStats().losses, 1u);
  const int connects_before = t.connects;

  a.Poll(200);  // 还在退避期
  EXPECT_EQ(t.connects, connects_before);

  a.Poll(600);  // 退避后重连
  EXPECT_EQ(a.State(), BusState::Up);
  EXPECT_GT(t.connects, connects_before);
}

TEST(Ctrl07, StaleDataTriggersReconnect) {
  FakeTransport t;
  t.rx.assign(4 * sizeof(float), 0);
  EipAdapter a(&t, Cfg());
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  t.healthy = false;  // 对端静默：Up 仍 true，但数据不推进
  a.Poll(100);
  EXPECT_EQ(a.State(), BusState::Reconnecting);
  EXPECT_EQ(a.GetStats().losses, 1u);
}

TEST(Ctrl07, ReconnectJitterStaysWithinBound) {
  FakeTransport t;
  EipAdapterConfig c = Cfg();
  c.reconnectMs = 100;
  c.reconnectJitterMs = 100;
  EipAdapter a(&t, c);
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  t.up = false;
  a.Poll(0);
  ASSERT_EQ(a.State(), BusState::Reconnecting);
  const int before = t.connects;

  a.Poll(99);  // 未到基数
  EXPECT_EQ(t.connects, before);
  a.Poll(250);  // 超过 基数+抖动上限
  EXPECT_EQ(a.State(), BusState::Up);
  EXPECT_GT(t.connects, before);
}

TEST(Ctrl07, ReadFailureCountsAndReturnsFalse) {
  FakeTransport t;
  t.rx.assign(4 * sizeof(float), 0);
  EipAdapter a(&t, Cfg());
  char err[64] = {0};
  ASSERT_TRUE(a.Connect(0, err, sizeof(err)));

  t.readOk = false;
  IoEntry out[4];
  std::size_t n = 1;
  EXPECT_FALSE(a.ReadInputs(out, 4, &n));
  EXPECT_EQ(n, 0u);
  EXPECT_EQ(a.GetStats().readFailures, 1u);
  EXPECT_EQ(a.LastFault().quality, Quality::Bad);
  EXPECT_EQ(a.LastFault().reason, Reason::CommError);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
