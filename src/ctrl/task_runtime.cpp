#include "task_runtime.h"

#include <algorithm>

namespace nexus {
namespace ctrl {

bool TaskRuntime::AddTask(const TaskConfig& cfg, std::string* error) {
  if (cfg.id.empty() || cfg.periodMs < 10) {
    if (error != nullptr) *error = "E_TASK: id required, period >= 10ms";
    return false;
  }
  if (cfg.priority > 31) {
    if (error != nullptr) *error = "E_TASK: priority out of range";
    return false;
  }
  for (const auto& t : tasks_) {
    if (t.config.id == cfg.id) {
      if (error != nullptr) *error = "E_TASK: duplicate id";
      return false;
    }
  }
  TaskInfo info;
  info.config = cfg;
  info.config.name = cfg.name.empty() ? cfg.id : cfg.name;
  tasks_.push_back(info);
  return true;
}

bool TaskRuntime::RemoveTask(const std::string& id) {
  const auto it = std::find_if(tasks_.begin(), tasks_.end(),
                               [&](const TaskInfo& t) { return t.config.id == id; });
  if (it == tasks_.end()) return false;
  tasks_.erase(it);
  return true;
}

bool TaskRuntime::SetEnabled(const std::string& id, bool enabled) {
  TaskInfo* t = Mutable(id);
  if (t == nullptr) return false;
  t->config.enabled = enabled;
  return true;
}

bool TaskRuntime::SetPaused(const std::string& id, bool paused) {
  TaskInfo* t = Mutable(id);
  if (t == nullptr) return false;
  t->paused = paused;
  return true;
}

bool TaskRuntime::ResetFault(const std::string& id, std::uint64_t nowMs) {
  TaskInfo* t = Mutable(id);
  if (t == nullptr) return false;
  t->fault = false;
  t->nextDueMs = nowMs;
  return true;
}

std::vector<TaskInfo> TaskRuntime::List() const { return tasks_; }

const TaskInfo* TaskRuntime::Find(const std::string& id) const {
  for (const auto& t : tasks_) {
    if (t.config.id == id) return &t;
  }
  return nullptr;
}

std::vector<std::string> TaskRuntime::Due(std::uint64_t nowMs) const {
  std::vector<const TaskInfo*> due;
  for (const auto& t : tasks_) {
    if (!t.config.enabled || t.paused || t.fault) continue;
    if (t.nextDueMs <= nowMs) due.push_back(&t);
  }
  std::sort(due.begin(), due.end(), [](const TaskInfo* a, const TaskInfo* b) {
    if (a->config.priority != b->config.priority) return a->config.priority < b->config.priority;
    return a->nextDueMs < b->nextDueMs;
  });
  std::vector<std::string> out;
  out.reserve(due.size());
  for (const auto* t : due) out.push_back(t->config.id);
  return out;
}

bool TaskRuntime::Complete(const std::string& id, std::uint64_t nowMs, std::uint64_t durationMs,
                           std::string* error) {
  TaskInfo* t = Mutable(id);
  if (t == nullptr) {
    if (error != nullptr) *error = "E_TASK: unknown task";
    return false;
  }
  t->lastDurationMs = durationMs;
  ++t->executions;
  if (t->config.watchdogMs > 0 && durationMs > t->config.watchdogMs) {
    ++t->overruns;
    t->fault = true;
    if (error != nullptr) *error = "E_TASK: watchdog overrun";
    return false;
  }
  t->nextDueMs = nowMs + t->config.periodMs;
  return true;
}

std::uint64_t TaskRuntime::NextDueMs() const {
  std::uint64_t next = 0;
  for (const auto& t : tasks_) {
    if (!t.config.enabled || t.paused || t.fault) continue;
    if (next == 0 || t.nextDueMs < next) next = t.nextDueMs;
  }
  return next;
}

TaskInfo* TaskRuntime::Mutable(const std::string& id) {
  for (auto& t : tasks_) {
    if (t.config.id == id) return &t;
  }
  return nullptr;
}

}  // namespace ctrl
}  // namespace nexus
