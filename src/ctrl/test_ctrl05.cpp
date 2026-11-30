// B 方案 M3：1oo2 状态机用例（确定性，不碰网络/真机）。
//
// 用假 witness（共享单张租约）驱动两个 Redundancy 实例，钉住四条不变量：
//   1. 同一时刻最多一个 Owner（租约唯一）；
//   2. Owner 续租被拒/租约过期 ⇒ 立刻自隔离（IsOwner=false）；
//   3. 对端失联且租约到期 ⇒ Shadow 接管，epoch 递增；
//   4. 摘要不一致 ⇒ Diverged，冻结接管资格。

#include "redundancy.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>

namespace nexus {
namespace ctrl {
namespace {

struct FakeWitness {
  char holder[24] = {0};
  std::int64_t expiry = 0;
  std::uint64_t epoch = 0;
  std::int64_t now = 0;
  int grants = 0;
  int denies = 0;
  bool blockAll = false;  // 强制拒绝（模拟“对端持租约”）
};

bool FakeAcquire(void* ctx, const char* holder, std::int64_t ttlMs,
                 std::uint64_t* epochOut) {
  auto* w = static_cast<FakeWitness*>(ctx);
  const bool free = w->holder[0] == '\0' || w->now >= w->expiry;
  const bool same = std::strcmp(w->holder, holder) == 0;
  if (!w->blockAll && (free || same)) {
    if (!same) {
      ++w->epoch;
      std::snprintf(w->holder, sizeof(w->holder), "%s", holder);
    }
    w->expiry = w->now + ttlMs;
    *epochOut = w->epoch;
    ++w->grants;
    return true;
  }
  ++w->denies;
  return false;
}

LeaseOps OpsFor(FakeWitness* w) {
  LeaseOps ops;
  ops.acquire = &FakeAcquire;
  ops.ctx = w;
  return ops;
}

RedundancyConfig DefaultCfg(std::uint32_t id) {
  RedundancyConfig c;
  c.nodeId = id;
  c.ttlMs = 300;
  c.renewMs = 100;
  c.peerDeadMs = 90;
  c.cooldownMs = 300;
  return c;
}

// 推进一个节点到 now：先 Tick（可能续租/晋升），再喂对端心跳（可选）。
void Advance(Redundancy* r, FakeWitness* w, std::int64_t now, std::uint64_t digest) {
  w->now = now;
  r->Tick(now, digest);
}

TEST(Ctrl05, FirstNodeBecomesOwner) {
  FakeWitness w;
  Redundancy r;
  ASSERT_TRUE(r.Init(DefaultCfg(1), OpsFor(&w), 0));
  EXPECT_EQ(r.GetRole(), Role::Owner);
  EXPECT_TRUE(r.IsOwner());
  EXPECT_EQ(r.Epoch(), 1u);
}

TEST(Ctrl05, SecondNodeIsShadowWhileLeaseHeld) {
  FakeWitness w;
  Redundancy a;
  Redundancy b;
  ASSERT_TRUE(a.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(b.Init(DefaultCfg(2), OpsFor(&w), 0));
  EXPECT_EQ(a.GetRole(), Role::Owner);
  EXPECT_EQ(b.GetRole(), Role::Shadow);
  EXPECT_FALSE(b.IsOwner());
}

TEST(Ctrl05, OwnerRenewsAndStaysOwner) {
  FakeWitness w;
  Redundancy r;
  ASSERT_TRUE(r.Init(DefaultCfg(1), OpsFor(&w), 0));
  for (std::int64_t t = 100; t <= 1000; t += 100) {
    Advance(&r, &w, t, 42);
    EXPECT_EQ(r.GetRole(), Role::Owner) << "t=" << t;
    EXPECT_TRUE(r.IsOwner()) << "t=" << t;
  }
  EXPECT_LE(r.GetStats().leaseLost, 0u);
}

TEST(Ctrl05, DeniedRenewSelfFencesImmediately) {
  FakeWitness w;
  Redundancy r;
  ASSERT_TRUE(r.Init(DefaultCfg(1), OpsFor(&w), 0));
  w.blockAll = true;  // 对端抢走了租约
  Advance(&r, &w, 100, 42);
  EXPECT_EQ(r.GetRole(), Role::Isolated);
  EXPECT_FALSE(r.IsOwner()) << "失去租约必须立刻停输出，不能等对端确认";
  EXPECT_GE(r.GetStats().leaseLost, 1u);
}

TEST(Ctrl05, LeaseExpirySelfFences) {
  FakeWitness w;
  Redundancy r;
  ASSERT_TRUE(r.Init(DefaultCfg(1), OpsFor(&w), 0));
  // 时间直接跨过 TTL（期间没有 Tick，无法续租）。
  Advance(&r, &w, 400, 42);
  EXPECT_EQ(r.GetRole(), Role::Isolated);
  EXPECT_FALSE(r.IsOwner());
}

TEST(Ctrl05, ShadowTakesOverAfterPeerDeath) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));
  EXPECT_EQ(owner.GetRole(), Role::Owner);
  EXPECT_EQ(shadow.GetRole(), Role::Shadow);

  // 影子先看到过 owner 的心跳。
  w.now = 0;
  shadow.OnPeerHeartbeat(0, true, 1, 42, 1);

  // owner 正常续租到 t=200（witness 里 expiry 至少 500）。
  for (std::int64_t t = 100; t <= 200; t += 100) {
    w.now = t;
    owner.Tick(t, 42);
    shadow.OnPeerHeartbeat(t, true, 1, 42, 1);
    shadow.Tick(t, 42);
  }
  EXPECT_EQ(shadow.GetRole(), Role::Shadow);

  // owner 消失：t=900 时租约早已过期，影子接管。
  w.now = 900;
  shadow.Tick(900, 42);
  EXPECT_EQ(shadow.GetRole(), Role::Owner) << "对端失联 + 租约到期后必须能接管";
  EXPECT_TRUE(shadow.IsOwner());
  EXPECT_EQ(shadow.Epoch(), 2u) << "接管必须产生新 epoch";
  EXPECT_EQ(shadow.GetStats().takenOver, 1u);
}

TEST(Ctrl05, DualOwnerClaimSelfFences) {
  FakeWitness w;
  Redundancy r;
  ASSERT_TRUE(r.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_EQ(r.GetRole(), Role::Owner);
  // 对端声称自己也是 Owner：fail-closed，本机停输出。
  r.OnPeerHeartbeat(10, true, r.Epoch(), 42, 1);
  EXPECT_EQ(r.GetRole(), Role::Isolated);
  EXPECT_FALSE(r.IsOwner());
  EXPECT_EQ(r.GetStats().dualOwnerSeen, 1u);
}

TEST(Ctrl05, DivergenceFreezesTakeover) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));
  w.now = 0;
  shadow.OnPeerHeartbeat(0, true, 1, 42, 1);

  // 本地摘要 42，对端摘要 99：连续 3 次 → Diverged。
  for (std::int64_t t = 30; t <= 90; t += 30) {
    shadow.Tick(t, 42);
    shadow.OnPeerHeartbeat(t, true, 1, 99, 1);
  }
  EXPECT_EQ(shadow.GetRole(), Role::Diverged);

  // 即使 owner 失联、租约过期，也不得接管。
  w.now = 900;
  shadow.Tick(900, 42);
  EXPECT_EQ(shadow.GetRole(), Role::Diverged) << "摘要不一致时必须冻结接管资格";
  EXPECT_FALSE(shadow.IsOwner());
}

TEST(Ctrl05, DivergenceRecoversAfterMatchingDigests) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));

  for (std::int64_t t = 30; t <= 90; t += 30) {
    shadow.Tick(t, 42);
    shadow.OnPeerHeartbeat(t, true, 1, 99, 1);
  }
  ASSERT_EQ(shadow.GetRole(), Role::Diverged);

  for (std::int64_t t = 120; t <= 240; t += 30) {
    shadow.Tick(t, 42);
    shadow.OnPeerHeartbeat(t, true, 1, 42, 1);
  }
  EXPECT_EQ(shadow.GetRole(), Role::Shadow) << "摘要恢复一致后应回到 Shadow（仍需租约才能接管）";
}

TEST(Ctrl05, ConfigMismatchBlocksTakeover) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  RedundancyConfig cfg = DefaultCfg(2);
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  shadow.SetConfigVersion(1);
  ASSERT_TRUE(shadow.Init(cfg, OpsFor(&w), 0));

  // 对端版本=2，本机=1：只记录不一致，不接管。
  shadow.OnPeerHeartbeat(0, true, 1, 42, 2);
  EXPECT_TRUE(shadow.ConfigMismatch());
  w.now = 900;  // owner 失联、租约过期
  shadow.Tick(900, 42);
  EXPECT_EQ(shadow.GetRole(), Role::Shadow) << "版本不一致时不得接管";
  EXPECT_FALSE(shadow.IsOwner());
}

TEST(Ctrl05, ConfigMismatchDoesNotCountAsDivergence) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));

  // 版本不同 + 摘要不同：属于 out_of_sync，不是“程序算错”，不得判 Diverged。
  for (std::int64_t t = 30; t <= 150; t += 30) {
    shadow.Tick(t, 42);
    shadow.OnPeerHeartbeat(t, true, 1, 99, 2);
  }
  EXPECT_EQ(shadow.GetRole(), Role::Shadow);
  EXPECT_EQ(shadow.GetStats().diverged, 0u);
  EXPECT_GE(shadow.GetStats().configMismatch, 1u);
}

TEST(Ctrl05, IsolatedPeerTriggersHandoverBeforePeerDeath) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));   // 租约到 t=300
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));
  ASSERT_EQ(shadow.GetRole(), Role::Shadow);

  // 对端还在发心跳，但宣告 isolated（主动让位）；租约过期后即可接管。
  shadow.OnPeerHeartbeat(290, false, 1, 42, 1, /*peerIsolated=*/true);
  w.now = 310;
  shadow.Tick(310, 42);
  EXPECT_EQ(shadow.GetRole(), Role::Owner)
      << "对端已宣告隔离且租约到期：应主动接管，而不是等心跳消失";
  EXPECT_EQ(shadow.GetStats().handoverIsolated, 1u);
  EXPECT_EQ(shadow.Epoch(), 2u);
}

TEST(Ctrl05, YieldDoesNotBypassLease) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));

  // 对端宣告隔离，但租约尚未过期（t=210 < 300）：不得接管。
  shadow.OnPeerHeartbeat(200, false, 1, 42, 1, true);
  w.now = 210;
  shadow.Tick(210, 42);
  EXPECT_EQ(shadow.GetRole(), Role::Shadow) << "让位也要等租约到期，租约仍是唯一所有权";
  EXPECT_EQ(shadow.GetStats().handoverIsolated, 0u);
}

TEST(Ctrl05, YieldIgnoredOnVersionMismatch) {
  FakeWitness w;
  Redundancy owner;
  Redundancy shadow;
  ASSERT_TRUE(owner.Init(DefaultCfg(1), OpsFor(&w), 0));
  ASSERT_TRUE(shadow.Init(DefaultCfg(2), OpsFor(&w), 0));

  shadow.OnPeerHeartbeat(290, false, 1, 42, /*peerConfigVersion=*/2, true);
  w.now = 310;
  shadow.Tick(310, 42);
  EXPECT_EQ(shadow.GetRole(), Role::Shadow)
      << "版本不一致时，即使对端让位也不得接管";
  EXPECT_EQ(shadow.GetStats().handoverIsolated, 0u);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
