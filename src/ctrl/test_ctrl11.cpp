// B 方案 M4-2：I/O 网关（适配器 ↔ IoImage）。
#include "io_gateway.h"

#include <gtest/gtest.h>

#include <vector>

namespace nexus {
namespace ctrl {
namespace {

class FakeBus : public IoBusAdapter {
 public:
  bool up = true;
  bool readOk = true;
  std::vector<IoEntry> lastTx;
  BusFault fault{};
  BusState state = BusState::Up;

  const char* Name() const noexcept override { return "fake"; }
  bool Connect(std::int64_t, char*, std::size_t) override { return true; }
  void Poll(std::int64_t) override {}
  bool ReadInputs(IoEntry* out, std::size_t cap, std::size_t* n) override {
    if (!readOk || cap < 2) return false;
    IoEntry a = MakeFloat(1, 11.0, 0);
    IoEntry b = MakeFloat(2, 22.0, 0);
    out[0] = a;
    out[1] = b;
    *n = 2;
    return true;
  }
  bool WriteOutputs(const IoEntry* outs, std::size_t count) override {
    lastTx.assign(outs, outs + count);
    return true;
  }
  BusState State() const noexcept override { return state; }
  BusStats GetStats() const noexcept override { return BusStats{}; }
  BusFault LastFault() const noexcept override { return fault; }
};

TEST(Ctrl11, PublishesInputsIntoImage) {
  FakeBus bus;
  IoGateway gw(&bus, 8);
  std::string err;
  ASSERT_TRUE(gw.Init(&err)) << err;
  gw.Step(100);

  IoEntry out[8];
  std::size_t n = 0;
  std::int64_t ts = 0;
  ASSERT_TRUE(gw.LatchInputs(out, 8, &n, &ts));
  ASSERT_EQ(n, 2u);
  EXPECT_DOUBLE_EQ(out[0].value.f, 11.0);
  EXPECT_EQ(ts, 100);
}

TEST(Ctrl11, ReadFailurePublishesBadFrameWithLastValues) {
  FakeBus bus;
  IoGateway gw(&bus, 8);
  std::string err;
  ASSERT_TRUE(gw.Init(&err)) << err;
  gw.Step(100);

  bus.readOk = false;
  bus.fault = BusFault{Quality::Bad, Reason::CommError};
  gw.Step(200);

  IoEntry out[8];
  std::size_t n = 0;
  std::int64_t ts = 0;
  ASSERT_TRUE(gw.LatchInputs(out, 8, &n, &ts));
  ASSERT_EQ(n, 2u);
  EXPECT_EQ(ts, 200);
  EXPECT_DOUBLE_EQ(out[0].value.f, 11.0);  // 值保留
  EXPECT_EQ(out[0].quality, Quality::Bad);   // 质量翻 Bad
  EXPECT_EQ(out[0].reason, Reason::CommError);
}

TEST(Ctrl11, WritesOutputsWhenUp) {
  FakeBus bus;
  IoGateway gw(&bus, 8);
  std::string err;
  ASSERT_TRUE(gw.Init(&err)) << err;
  IoEntry outs[2] = {MakeFloat(1, 3.5, 0), MakeInt(2, 9, 0)};
  gw.SetOutputs(outs, 2);
  gw.Step(100);
  ASSERT_EQ(bus.lastTx.size(), 2u);
  EXPECT_DOUBLE_EQ(bus.lastTx[0].value.f, 3.5);
}

TEST(Ctrl11, NoWriteWhenDown) {
  FakeBus bus;
  bus.state = BusState::Down;
  IoGateway gw(&bus, 8);
  std::string err;
  ASSERT_TRUE(gw.Init(&err)) << err;
  IoEntry outs[1] = {MakeFloat(1, 1.0, 0)};
  gw.SetOutputs(outs, 1);
  gw.Step(100);
  EXPECT_TRUE(bus.lastTx.empty());
}

TEST(Ctrl11, InitRejectsBadConfig) {
  IoGateway gw(nullptr, 8);
  std::string err;
  EXPECT_FALSE(gw.Init(&err));
  FakeBus bus;
  IoGateway zero(&bus, 0);
  EXPECT_FALSE(zero.Init(&err));
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
