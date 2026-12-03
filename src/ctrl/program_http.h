#ifndef NEXUS_CTRL_PROGRAM_HTTP_H
#define NEXUS_CTRL_PROGRAM_HTTP_H

// 控制器侧程序服务：把 ProgramStore 暴露成契约 13 §6 的 HTTP 接口。
//
//   POST /ctrl/program/load      body = .nsc 包   -> {id,input,output,local,instr}
//   POST /ctrl/program/activate  {"id":"3"}       -> {active,previous}
//   POST /ctrl/program/rollback                   -> {active,previous}
//   GET  /ctrl/program/state                      -> {active,previous,slots:[...]}
//
// 只监听本机/内网，令牌校验（X-Nexus-Ctrl-Token）；工程操作低频，
// 单线程顺序处理即可，不引入第三方网络库。

#include "program_store.h"
#include "task_runtime.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace nexus {
namespace ctrl {

struct DebugState {
  std::atomic<bool> paused{false};
  std::atomic<bool> step{false};
  std::atomic<std::uint64_t> scans{0};
};

struct HttpReply {
  int status = 200;
  std::string body;
};

class ProgramHttpServer {
 public:
  explicit ProgramHttpServer(ProgramStore* store) : store_(store) {}
  ~ProgramHttpServer() { Stop(); }

  ProgramHttpServer(const ProgramHttpServer&) = delete;
  ProgramHttpServer& operator=(const ProgramHttpServer&) = delete;

  void SetToken(std::string token) { token_ = std::move(token); }
  void SetDebugState(DebugState* debug) { debug_ = debug; }
  void SetTaskRuntime(TaskRuntime* tasks, std::string taskFile) { tasks_ = tasks; taskFile_ = std::move(taskFile); }

  bool Start(std::uint16_t port, std::string* error);
  void Stop();
  std::uint16_t Port() const noexcept { return port_; }

  // 纯路由（无 socket），便于单测。
  HttpReply Handle(const std::string& method, const std::string& path,
                   const std::string& body, const std::string& token) const;

 private:
  void Loop();
  void ServeConn(int fd);

  ProgramStore* store_ = nullptr;
  DebugState* debug_ = nullptr;
  TaskRuntime* tasks_ = nullptr;
  std::string taskFile_;
  std::string token_;
  int listenFd_ = -1;
  std::uint16_t port_ = 0;
  std::thread thread_;
  std::atomic<bool> running_{false};
};

}  // namespace ctrl
}  // namespace nexus

#endif  // NEXUS_CTRL_PROGRAM_HTTP_H
