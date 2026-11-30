// B 方案 M4-2：总线故障 → 质量/原因码。
#include "bus_diagnostics.h"

#include <gtest/gtest.h>

#include <cstring>

namespace nexus {
namespace ctrl {
namespace {

TEST(Ctrl10, UpWithoutFailureIsGood) {
  const BusFault f = FaultFor(BusState::Up, false, false);
  EXPECT_EQ(f.quality, Quality::Good);
  EXPECT_EQ(f.reason, Reason::None);
}

TEST(Ctrl10, NotConnectedAndReconnecting) {
  EXPECT_EQ(FaultFor(BusState::Down, false, false).reason, Reason::NotConnected);
  EXPECT_EQ(FaultFor(BusState::Connecting, false, false).reason, Reason::NotConnected);
  const BusFault r = FaultFor(BusState::Reconnecting, false, false);
  EXPECT_EQ(r.quality, Quality::Bad);
  EXPECT_EQ(r.reason, Reason::CommError);
}

TEST(Ctrl10, ReadWriteFailureIsCommError) {
  EXPECT_EQ(FaultFor(BusState::Up, true, false).reason, Reason::CommError);
  EXPECT_EQ(FaultFor(BusState::Up, false, true).reason, Reason::CommError);
  EXPECT_EQ(FaultFor(BusState::Up, true, true).quality, Quality::Bad);
}

TEST(Ctrl10, MarkFaultKeepsValues) {
  IoEntry e[3] = {MakeFloat(1, 1.5, 0), MakeInt(2, 7, 0), MakeFloat(3, -2.0, 0)};
  MarkFault(e, 3, Reason::CommError);
  for (int i = 0; i < 3; ++i) {
    EXPECT_EQ(e[i].quality, Quality::Bad);
    EXPECT_EQ(e[i].reason, Reason::CommError);
  }
  EXPECT_DOUBLE_EQ(e[0].value.f, 1.5);
  EXPECT_EQ(e[1].value.i, 7);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
