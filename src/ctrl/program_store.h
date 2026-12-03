#ifndef NEXUS_CTRL_PROGRAM_STORE_H
#define NEXUS_CTRL_PROGRAM_STORE_H

// M5 第 2 步：控制器侧程序仓库（下载 / 原子替换 / 回滚）。
//
// 目标：
//   · 管理器线程 Load/Activate/Rollback，扫描线程只读 Current() 指针；
//   · Activate 用 atomic exchange 切换，**不阻塞当前扫描拍**；
//   · 旧程序不立即释放（回滚 + 扫描线程仍在用），最多 3 个槽；
//   · 在线修改只允许“输入/输出点数不变”的程序，否则拒绝（见 04 §9）。

#include "program.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {

class ProgramStore {
 public:
  static constexpr std::size_t kSlots = 3;

  struct Info {
    std::uint32_t id = 0;
    std::uint32_t inputCount = 0;
    std::uint32_t outputCount = 0;
    std::uint32_t instrCount = 0;
    std::uint32_t crc = 0;
    bool active = false;
    bool previous = false;
  };

  bool Init(std::string* error = nullptr);
  // 指定持久化目录；失败返回 false。空目录 = 纯内存（测试用）。
  bool InitAt(const std::string& dir, std::string* error = nullptr);

  // 载入程序包（.nsc），成功返回分配的程序 id（不激活）。
  bool Load(const std::uint8_t* data, std::size_t size, std::uint32_t* idOut,
            std::string* error);

  // 激活已载入的程序；要求与当前程序的输入/输出点数一致。
  bool Activate(std::uint32_t id, std::string* error);

  // 回滚到上一个激活的程序。
  bool Rollback(std::string* error);

  Program* Current() const noexcept {
    return current_.load(std::memory_order_acquire);
  }
  std::uint32_t CurrentId() const noexcept { return currentId_.load(std::memory_order_acquire); }
  std::uint32_t PreviousId() const noexcept { return previousId_.load(std::memory_order_acquire); }

  std::vector<Info> List() const;

  // 局部变量快照（retain 的过渡实现：当前活动程序全部局部变量）。
  bool SnapshotLocals(std::string* error = nullptr);
  bool RestoreLocals(std::string* error = nullptr);
  bool PersistBindings() const;
  bool RestoreBindings();
  bool PersistMasks() const;
  bool RestoreMasks();
  bool PersistForces() const;
  bool RestoreForces();
  bool PersistVars() const;
  bool RestoreVars();
  bool PersistBreakpoints() const;
  bool RestoreBreakpoints();

  // 运行期点位绑定：输入/输出下标 -> 控制器点名称（DI0..DO15/AI0..AO7）。
  bool SetBindings(std::uint32_t id, const std::vector<std::string>& inputs,
                   const std::vector<std::string>& outputs, std::string* error);
  bool Bindings(std::uint32_t id, std::vector<std::string>* inputs,
                std::vector<std::string>* outputs) const;

  // 多任务：每任务独立 Program 与绑定。
  bool LoadTaskProgram(const std::string& taskId, const std::uint8_t* data, std::size_t size,
                       std::string* error);
  std::shared_ptr<Program> TaskProgram(const std::string& taskId) const;
  bool SetTaskBindings(const std::string& taskId, const std::vector<std::string>& inputs,
                       const std::vector<std::string>& outputs, std::string* error);
  bool TaskBindings(const std::string& taskId, std::vector<std::string>* inputs,
                    std::vector<std::string>* outputs) const;

 private:
  struct TaskSlot {
    std::string id;
    std::shared_ptr<Program> program;
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
  };

  struct Slot {
    std::unique_ptr<Program> program;
    std::uint32_t id = 0;
    std::uint32_t inputCount = 0;
    std::uint32_t outputCount = 0;
    std::uint32_t localCount = 0;
    std::uint32_t instrCount = 0;
    std::uint32_t crc = 0;
    std::vector<std::string> inputBindings;
    std::vector<std::string> outputBindings;
    std::vector<Instr> code;
    std::vector<std::uint8_t> retainMask;
    bool used = false;
  };

  int FindSlot(std::uint32_t id) const;
  int AllocateSlot(std::string* error);

  bool Persist(std::string* error);
  bool Restore(std::string* error);
  std::string StatePath() const;
  std::string ForcePath() const;
  std::string VarsPath() const;
  std::string BreakpointsPath() const;
  std::string TaskProgramPath(const std::string& id) const;
  std::string TaskBindingsPath(const std::string& id) const;
  void PersistTaskProgram(const std::string& id, const std::uint8_t* data, std::size_t size) const;
  void RestoreTaskPrograms();

  std::array<Slot, kSlots> slots_{};
  std::vector<TaskSlot> taskSlots_;
  std::atomic<Program*> current_{nullptr};
  std::atomic<std::uint32_t> currentId_{0};
  std::atomic<std::uint32_t> previousId_{0};
  int currentIdx_ = -1;
  int previousIdx_ = -1;
  std::uint32_t nextId_ = 1;
  bool initialised_ = false;
  bool persistent_ = false;
  std::string dir_;
  mutable std::mutex mu_;
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_PROGRAM_STORE_H
