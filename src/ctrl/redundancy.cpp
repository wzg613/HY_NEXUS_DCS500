#include "redundancy.h"

#include <cstdio>

namespace nexus {
namespace ctrl {

const char* ToString(Role role) noexcept {
  switch (role) {
    case Role::Init: return "init";
    case Role::Shadow: return "shadow";
    case Role::Owner: return "owner";
    case Role::Isolated: return "isolated";
    case Role::Diverged: return "diverged";
  }
  return "unknown";
}

bool Redundancy::Init(const RedundancyConfig& config, LeaseOps lease, std::int64_t nowMs) {
  if (config.ttlMs <= 0 || config.renewMs <= 0 || config.renewMs * 2 > config.ttlMs) {
    return false;  // 续租间隔必须 ≤ TTL/2，否则“续租前就过期”是配置缺陷
  }
  if (config.peerDeadMs <= 0 || config.cooldownMs < 0) return false;
  cfg_ = config;
  lease_ = lease;
  std::snprintf(holder_, sizeof(holder_), "node-%u", static_cast<unsigned>(cfg_.nodeId));
  role_ = Role::Init;
  leaseValid_ = false;
  epoch_ = 0;
  lastPeerMs_ = nowMs;
  peerSeen_ = false;
  mismatchRun_ = 0;
  matchRun_ = 0;
  reason_ = "init";
  stats_ = Stats{};
  lastAttemptMs_ = nowMs - (cfg_.renewMs / 2 + 1);  // 首次申请不受限速影响

  if (TryAcquire(nowMs, "initial")) {
    Transition(Role::Owner, "initial_acquired", nowMs);
  } else {
    Transition(Role::Shadow, "initial_denied", nowMs);
  }
  return true;
}

bool Redundancy::AttemptAllowed(std::int64_t nowMs) const noexcept {
  // 限速：至少间隔 renewMs/2（下限 10ms）。否则 shadow 每 5ms 一次
  // “申请被拒”会把 witness 打成每秒 200 次请求（实测 denied=1533/8s）。
  const std::int64_t interval = cfg_.renewMs / 2 > 10 ? cfg_.renewMs / 2 : 10;
  return nowMs - lastAttemptMs_ >= interval;
}

bool Redundancy::TryAcquire(std::int64_t nowMs, const char* reason) {
  (void)reason;
  lastAttemptMs_ = nowMs;
  if (lease_.acquire == nullptr) {
    leaseValid_ = false;
    return false;
  }
  std::uint64_t epoch = 0;
  const bool granted = lease_.acquire(lease_.ctx, holder_, cfg_.ttlMs, &epoch);
  if (!granted) {
    leaseValid_ = false;
    ++stats_.leaseDenied;
    return false;
  }
  leaseValid_ = true;
  epoch_ = epoch;
  lastGrantMs_ = nowMs;
  lastRenewMs_ = nowMs;
  return true;
}

void Redundancy::Transition(Role next, const char* reason, std::int64_t nowMs) {
  if (next == role_ && reason_ == reason) return;
  role_ = next;
  reason_ = reason;
  ++stats_.transitions;
  if (next == Role::Owner) {
    leaseValid_ = true;
  } else {
    // 只要不是 Owner，就必须立刻不可驱动 —— 自隔离的核心语义。
    leaseValid_ = false;
  }
  if (next == Role::Isolated) isolatedAtMs_ = nowMs;
}

void Redundancy::OnPeerHeartbeat(std::int64_t nowMs, bool peerIsOwner,
                                 std::uint64_t peerEpoch, std::uint64_t peerDigest,
                                 std::uint32_t peerConfigVersion, bool peerIsolated) {
  lastPeerMs_ = nowMs;
  peerSeen_ = true;
  peerIsolated_ = peerIsolated;

  // 版本不一致：不参与摘要比对（拿两份不同程序比输出没有意义），并记录时间。
  if (peerConfigVersion != configVersion_) {
    if (!configMismatch_) ++stats_.configMismatch;
    configMismatch_ = true;
    lastMismatchMs_ = nowMs;
    return;
  }
  configMismatch_ = false;

  // 双主检测：同一时刻只允许一个 Owner。若对端声称 Owner 而本机也是 Owner，
  // 说明租约/时钟出了问题 —— fail-closed：本机立刻停输出（宁可短暂停机，不可双写）。
  if (peerIsOwner && role_ == Role::Owner && peerEpoch >= epoch_) {
    ++stats_.dualOwnerSeen;
    ++stats_.leaseLost;
    Transition(Role::Isolated, "dual_owner_detected", nowMs);
    return;
  }

  if (peerDigest == localDigest_) {
    ++matchRun_;
    mismatchRun_ = 0;
  } else {
    ++mismatchRun_;
    matchRun_ = 0;
  }

  if (role_ == Role::Shadow && mismatchRun_ >= cfg_.divergenceLimit) {
    ++stats_.diverged;
    Transition(Role::Diverged, "digest_mismatch", nowMs);
    return;
  }
  if (role_ == Role::Diverged && matchRun_ >= 5) {
    Transition(Role::Shadow, "digest_recovered", nowMs);
  }
}

void Redundancy::Tick(std::int64_t nowMs, std::uint64_t localDigest) {
  localDigest_ = localDigest;

  switch (role_) {
    case Role::Init: {
      if (TryAcquire(nowMs, "init_tick")) {
        Transition(Role::Owner, "init_acquired", nowMs);
      } else {
        Transition(Role::Shadow, "init_denied", nowMs);
      }
      break;
    }
    case Role::Owner: {
      if (!leaseValid_) {
        ++stats_.leaseLost;
        Transition(Role::Isolated, "lease_invalid", nowMs);
        break;
      }
      if (nowMs - lastGrantMs_ >= cfg_.ttlMs) {
        // 续租窗口内没有成功续租：租约已过期，必须立刻停输出。
        ++stats_.leaseLost;
        Transition(Role::Isolated, "lease_expired", nowMs);
        break;
      }
      if (nowMs - lastRenewMs_ >= cfg_.renewMs) {
        if (TryAcquire(nowMs, "renew")) {
          lastRenewMs_ = nowMs;
        } else {
          ++stats_.leaseLost;
          Transition(Role::Isolated, "lease_denied", nowMs);
        }
      }
      break;
    }
    case Role::Shadow: {
      // 版本不一致 ⇒ 不接管：宁可双停，不可带错程序接管。
      // 该标记只能由“收到一致版本的 heartbeat”清除，不随时间自动过期。
      const bool versionBlocked = configMismatch_;
      const bool peerAlive = peerSeen_ && (nowMs - lastPeerMs_ < cfg_.peerDeadMs);
      const bool peerGone = peerSeen_ && !peerAlive;
      // 主动让位：对端还活着、但已宣告 isolated ⇒ 只要租约到期就接管，
      // 不必等心跳消失（否则 witness 单点故障会演变成“双停”）。
      const bool peerYielded = peerAlive && peerIsolated_;
      if ((peerGone || peerYielded) && !versionBlocked) {
        if (peerGone) ++stats_.peerLost;
        if (AttemptAllowed(nowMs) && TryAcquire(nowMs, peerGone ? "peer_dead" : "peer_isolated")) {
          ++stats_.takenOver;
          if (peerYielded) ++stats_.handoverIsolated;
          Transition(Role::Owner, peerGone ? "peer_dead_acquired" : "peer_isolated_acquired",
                     nowMs);
        }
      }
      break;
    }
    case Role::Isolated: {
      if (nowMs - isolatedAtMs_ >= cfg_.cooldownMs && AttemptAllowed(nowMs)) {
        if (TryAcquire(nowMs, "reacquire")) {
          Transition(Role::Owner, "reacquired", nowMs);
        }
      }
      break;
    }
    case Role::Diverged: {
      if (peerSeen_ && nowMs - lastPeerMs_ < cfg_.peerDeadMs && matchRun_ >= 5) {
        Transition(Role::Shadow, "digest_recovered", nowMs);
      }
      break;
    }
  }
}

}  // namespace ctrl
}  // namespace nexus
