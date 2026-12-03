#ifndef NEXUS_CTRL_TASK_RUNTIME_H
#define NEXUS_CTRL_TASK_RUNTIME_H

// 多任务运行时骨架（阶段1）：
// - 任务配置/周期/优先级/看门狗；
// - 单线程非抢占调度：Due() 给出到期任务，Complete() 推进下次到期；
// - 暂停/故障任务不再参与调度；
// - 本文件不执行 Program，由控制循环绑定。

#include <cstdint>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

struct TaskConfig {
  std::string id;
  std::string name;
  std::uint32_t periodMs = 100;
  std::uint32_t priority = 10;
  std::uint32_t watchdogMs = 0;
  bool enabled = true;
};

struct TaskInfo {
  TaskConfig config;
  std::uint64_t nextDueMs = 0;
  std::uint64_t executions = 0;
  std::uint64_t overruns = 0;
  std::uint64_t lastDurationMs = 0;
  bool paused = false;
  bool step = false;
  bool fault = false;
  std::string lastError;
};

class TaskRuntime {
 public:
  bool AddTask(const TaskConfig& cfg, std::string* error = nullptr);
  bool UpdateTask(const TaskConfig& cfg, std::string* error = nullptr);
  bool RemoveTask(const std::string& id);
  bool SetEnabled(const std::string& id, bool enabled);
  bool SetPaused(const std::string& id, bool paused);
  bool RequestStep(const std::string& id);
  bool FaultTask(const std::string& id, const std::string& error);
  bool ResetFault(const std::string& id, std::uint64_t nowMs);

  std::vector<TaskInfo> List() const;
  const TaskInfo* Find(const std::string& id) const;

  // 返回到期任务 id，按优先级升序（数值小优先）。
  std::vector<std::string> Due(std::uint64_t nowMs) const;

  // 执行完成：durationMs 超看门狗则任务 fault，返回 false。
  bool Complete(const std::string& id, std::uint64_t nowMs, std::uint64_t durationMs,
                std::string* error = nullptr);

  std::uint64_t NextDueMs() const;
  bool Save(const std::string& path, std::string* error = nullptr) const;
  bool Load(const std::string& path, std::string* error = nullptr);

 private:
  TaskInfo* Mutable(const std::string& id);
  std::vector<TaskInfo> tasks_;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_TASK_RUNTIME_H
