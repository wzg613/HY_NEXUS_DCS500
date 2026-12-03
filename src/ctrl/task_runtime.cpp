#include "task_runtime.h"

#include <algorithm>
#include <cstdio>
#include <cerrno>
#include <cstring>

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
  if (paused) t->step = false;
  return true;
}

bool TaskRuntime::RequestStep(const std::string& id) {
  TaskInfo* t = Mutable(id);
  if (t == nullptr) return false;
  t->paused = true;
  t->step = true;
  return true;
}

bool TaskRuntime::FaultTask(const std::string& id, const std::string& error) {
  TaskInfo* t = Mutable(id);
  if (t == nullptr) return false;
  t->fault = true;
  t->paused = false;
  t->step = false;
  t->lastError = error;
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
    if (!t.config.enabled || t.fault) continue;
    if (t.paused && !t.step) continue;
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
  if (t->step) { t->step = false; t->paused = true; }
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
    if (!t.config.enabled || t.fault) continue;
    if (t.paused && !t.step) continue;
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

bool TaskRuntime::UpdateTask(const TaskConfig& cfg, std::string* error) {
  TaskInfo* t = Mutable(cfg.id);
  if (t == nullptr) {
    if (error != nullptr) *error = "E_TASK: unknown task";
    return false;
  }
  if (cfg.periodMs < 10 || cfg.priority > 31) {
    if (error != nullptr) *error = "E_TASK: period/priority invalid";
    return false;
  }
  t->config = cfg;
  t->config.name = cfg.name.empty() ? cfg.id : cfg.name;
  return true;
}

bool TaskRuntime::Save(const std::string& path, std::string* error) const {
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (f == nullptr) {
    if (error != nullptr) *error = std::string("E_TASK: open ") + tmp + ": " + std::strerror(errno);
    return false;
  }
  for (const auto& t : tasks_) {
    std::fprintf(f, "%s|%s|%u|%u|%u|%d\n", t.config.id.c_str(), t.config.name.c_str(),
                 t.config.periodMs, t.config.priority, t.config.watchdogMs,
                 t.config.enabled ? 1 : 0);
  }
  std::fclose(f);
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

bool TaskRuntime::Load(const std::string& path, std::string* error) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (f == nullptr) return errno == ENOENT;
  tasks_.clear();
  char id[128], name[128];
  unsigned period = 0, priority = 0, watchdog = 0;
  int enabled = 1;
  while (std::fscanf(f, "%127[^|]|%127[^|]|%u|%u|%u|%d\n", id, name, &period, &priority,
                     &watchdog, &enabled) == 6) {
    TaskConfig cfg;
    cfg.id = id; cfg.name = name; cfg.periodMs = period; cfg.priority = priority;
    cfg.watchdogMs = watchdog; cfg.enabled = enabled != 0;
    TaskInfo info; info.config = cfg; tasks_.push_back(info);
  }
  std::fclose(f);
  return true;
}

}  // namespace ctrl
}  // namespace nexus
