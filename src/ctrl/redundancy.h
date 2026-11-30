#ifndef NEXUS_CTRL_REDUNDANCY_H
#define NEXUS_CTRL_REDUNDANCY_H

// B 方案（DCS-lite）M3：1oo2 控制器状态机（可用性冗余，**不是**安全表决）。
//
// 设计依据：docs/HY-DCS500-B方案落地设计-2026-11-23.md §6、docs/dcs/02（待建）。
//
// 不变量（任何一条退化都必须红）：
//   1. 同一时刻最多一个 Owner —— 由 witness 租约唯一授予（epoch 单调）；
//   2. 失去租约的 Owner 必须**立刻**停输出（自隔离），不得等对端确认；
//   3. Shadow 不驱动输出；它只算、只比摘要；
//   4. 摘要连续不一致 ⇒ Diverged，**冻结接管资格**（防止带病接管）。
//
// 本类不碰网络/时间源：租约通过 `LeaseOps` 注入（测试用假租约），
// 时间由调用方传入单调毫秒 —— 因此状态迁移可确定性测试，不依赖真机。

#include <cstdint>
#include <string>

namespace nexus {
namespace ctrl {

enum class Role : std::uint8_t {
  Init = 0,
  Shadow,    // 跟随：计算但不驱动输出
  Owner,     // 持有租约：唯一允许驱动输出
  Isolated,  // 自隔离：曾拥有但已失去，冷却后重新申请
  Diverged,  // 摘要不一致：冻结接管资格
};

const char* ToString(Role role) noexcept;

struct RedundancyConfig {
  std::uint32_t nodeId = 1;
  std::int64_t ttlMs = 300;       // 租约 TTL
  std::int64_t renewMs = 100;     // 续租间隔（≤ ttl/2）
  std::int64_t peerDeadMs = 90;   // 对端心跳丢失判定（3 × 30 ms）
  std::int64_t cooldownMs = 500;  // 自隔离后重新申请租约的冷却
  int divergenceLimit = 3;        // 连续摘要不一致次数 → Diverged
};

// 租约接口：acquire 兼续租/重入；返回 false = 被拒（对端持有）。
struct LeaseOps {
  bool (*acquire)(void* ctx, const char* holder, std::int64_t ttlMs,
                  std::uint64_t* epochOut) = nullptr;
  void* ctx = nullptr;
};

class Redundancy {
 public:
  bool Init(const RedundancyConfig& config, LeaseOps lease, std::int64_t nowMs);

  // 收到对端心跳（未收到时不要调用；超时由 Tick 用 lastPeerMs 判定）。
  // peerConfigVersion 与本地不一致 ⇒ 标记 out_of_sync：不参与摘要比对，
  // 且在失联后**不接管**（拿错版本的程序接管比停机更危险）。
  // peerIsolated：对端宣告“我已自隔离（不再驱动输出）”。影子据此可提前接管
  // （不必等对端心跳消失）——这是“隔离时主动让位”的接收侧。
  void OnPeerHeartbeat(std::int64_t nowMs, bool peerIsOwner, std::uint64_t peerEpoch,
                       std::uint64_t peerDigest, std::uint32_t peerConfigVersion,
                       bool peerIsolated = false);

  void SetConfigVersion(std::uint32_t version) noexcept { configVersion_ = version; }
  std::uint32_t ConfigVersion() const noexcept { return configVersion_; }
  bool ConfigMismatch() const noexcept { return configMismatch_; }

  // 周期推进：续租/晋升/冷却/仲裁都在这里发生。
  void Tick(std::int64_t nowMs, std::uint64_t localDigest);

  Role GetRole() const noexcept { return role_; }
  bool IsOwner() const noexcept { return role_ == Role::Owner && leaseValid_; }
  std::uint64_t Epoch() const noexcept { return epoch_; }
  const char* LastReason() const noexcept { return reason_; }
  // 距最后一次收到对端心跳的毫秒数（-1 = 从未收到）。用于测量“失联→接管”时长。
  std::int64_t PeerAgeMs(std::int64_t nowMs) const noexcept {
    return peerSeen_ ? nowMs - lastPeerMs_ : -1;
  }

  struct Stats {
    std::uint64_t transitions = 0;
    std::uint64_t leaseDenied = 0;
    std::uint64_t leaseLost = 0;      // 到期或被拒导致的停输出
    std::uint64_t peerLost = 0;
    std::uint64_t takenOver = 0;      // Shadow → Owner
    std::uint64_t diverged = 0;
    std::uint64_t dualOwnerSeen = 0;  // 对端声称 Owner 且本机也是 Owner（不应发生）
    std::uint64_t configMismatch = 0; // 观察到版本不一致的次数
    std::uint64_t handoverIsolated = 0;  // 因对端宣告隔离而接管（主动让位）
  };
  const Stats& GetStats() const noexcept { return stats_; }

 private:
  bool TryAcquire(std::int64_t nowMs, const char* reason);
  bool AttemptAllowed(std::int64_t nowMs) const noexcept;
  void Transition(Role next, const char* reason, std::int64_t nowMs);

  RedundancyConfig cfg_{};
  char holder_[24] = {0};  // "node-<id>"：witness 用它区分持有者
  LeaseOps lease_{};
  Role role_ = Role::Init;
  bool leaseValid_ = false;
  std::uint64_t epoch_ = 0;
  std::int64_t lastGrantMs_ = 0;
  std::int64_t lastRenewMs_ = 0;
  std::int64_t lastPeerMs_ = 0;
  std::int64_t isolatedAtMs_ = 0;
  std::int64_t lastAttemptMs_ = 0;  // 申请限速：避免 5ms 轮询把 witness 打爆
  bool peerSeen_ = false;
  int mismatchRun_ = 0;
  int matchRun_ = 0;
  std::uint64_t localDigest_ = 0;
  std::uint32_t configVersion_ = 1;
  bool configMismatch_ = false;
  bool peerIsolated_ = false;   // 最近一次心跳里对端是否宣告隔离
  std::int64_t lastMismatchMs_ = 0;
  const char* reason_ = "init";
  Stats stats_{};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_REDUNDANCY_H
