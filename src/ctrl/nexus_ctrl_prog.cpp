// 控制器侧程序服务：nexus-ctrl-prog [--port 8099] [--modbus-port 0]
// 可选 --modbus-port 1502 时，本进程同时提供 Modbus 从站并按绑定执行活动程序。
// 令牌取 NEXUS_CTRL_TOKEN（空 = 不校验，仅限本机调试）。
#include "program_http.h"
#include "task_runtime.h"
#include "program_store.h"
#include "io_image.h"
#include "modbus_slave.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

volatile std::sig_atomic_t g_stop = 0;
void OnSignal(int) { g_stop = 1; }

struct PointRef {
  char kind = 0;  // D=DI, Q=DO, A=AI, O=AO
  int index = 0;
};

bool ParsePoint(const std::string& name, PointRef* out) {
  if (name.size() < 3) return false;
  std::string prefix = name.substr(0, 2);
  const int idx = std::atoi(name.c_str() + 2);
  if (prefix == "DI" && idx >= 0 && idx < 16) { out->kind = 'D'; out->index = idx; return true; }
  if (prefix == "DO" && idx >= 0 && idx < 16) { out->kind = 'Q'; out->index = idx; return true; }
  if (prefix == "AI" && idx >= 0 && idx < 8) { out->kind = 'A'; out->index = idx; return true; }
  if (prefix == "AO" && idx >= 0 && idx < 8) { out->kind = 'O'; out->index = idx; return true; }
  return false;
}

double ReadPoint(const nexus::ctrl::ModbusTcpSlave& slave, const PointRef& p) {
  switch (p.kind) {
    case 'D': return slave.Di(static_cast<std::size_t>(p.index)) ? 1.0 : 0.0;
    case 'Q': return slave.Do(static_cast<std::size_t>(p.index)) ? 1.0 : 0.0;
    case 'A': return slave.Ai(static_cast<std::size_t>(p.index));
    case 'O': return slave.Ao(static_cast<std::size_t>(p.index));
    default: return 0.0;
  }
}

void WritePoint(nexus::ctrl::ModbusTcpSlave* slave, const PointRef& p, double v) {
  switch (p.kind) {
    case 'Q': slave->SetDo(static_cast<std::size_t>(p.index), v != 0.0); break;
    case 'O': slave->SetAo(static_cast<std::size_t>(p.index), v); break;
    default: break;  // DI/AI 只读
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::uint16_t port = 8099;
  std::uint16_t modbusPort = 0;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
    } else if (std::strcmp(argv[i], "--modbus-port") == 0 && i + 1 < argc) {
      modbusPort = static_cast<std::uint16_t>(std::atoi(argv[++i]));
    }
  }
  const char* tokenEnv = std::getenv("NEXUS_CTRL_TOKEN");
  const std::string token = tokenEnv != nullptr ? tokenEnv : "";

  nexus::ctrl::ProgramStore store;
  std::string err;
  if (!store.Init(&err)) {
    std::fprintf(stderr, "store init: %s\n", err.c_str());
    return 1;
  }
  if (!store.RestoreLocals(&err)) {
    std::fprintf(stderr, "restore locals: %s\n", err.c_str());
  }
  if (!store.RestoreBindings()) {
    std::fprintf(stderr, "restore bindings failed\n");
  }
  if (!store.RestoreMasks()) {
    std::fprintf(stderr, "restore retain masks failed\n");
  }
  nexus::ctrl::TaskRuntime tasks;
  const char* taskEnv = std::getenv("NEXUS_TASK_FILE");
  const std::string taskFile = taskEnv != nullptr ? taskEnv : "/var/lib/nexus/programs/tasks.txt";
  std::string terr;
  if (!tasks.Load(taskFile, &terr)) std::fprintf(stderr, "tasks load: %s\n", terr.c_str());
  nexus::ctrl::DebugState debug;
  nexus::ctrl::ProgramHttpServer server(&store);
  server.SetDebugState(&debug);
  server.SetTaskRuntime(&tasks, taskFile);
  server.SetToken(token);
  if (!server.Start(port, &err)) {
    std::fprintf(stderr, "start: %s\n", err.c_str());
    return 1;
  }

  nexus::ctrl::ModbusTcpSlave slave;
  bool modbusOn = false;
  std::thread ctrlThread;
  if (modbusPort != 0) {
    if (!slave.Start(modbusPort, &err)) {
      std::fprintf(stderr, "modbus start: %s\n", err.c_str());
      server.Stop();
      return 1;
    }
    modbusOn = true;
    ctrlThread = std::thread([&store, &slave, &debug, &tasks]() {
      auto nowMs = []() -> std::uint64_t {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
      };
      auto runProgram = [&](nexus::ctrl::Program* p, const std::vector<std::string>& ins,
                            const std::vector<std::string>& outs) -> bool {
        if (p == nullptr) return false;
        std::vector<nexus::ctrl::IoEntry> in(ins.size());
        for (std::size_t i = 0; i < ins.size(); ++i) {
          PointRef ref;
          const double v = ParsePoint(ins[i], &ref) ? ReadPoint(slave, ref) : 0.0;
          in[i] = nexus::ctrl::MakeFloat(static_cast<std::uint32_t>(i + 1), v, 0);
        }
        nexus::ctrl::IoEntry out[64]{};
        std::size_t n = 0;
        if (!p->Exec(in.data(), in.size(), out, 64, &n)) return false;
        debug.paused.store(p->Paused());
        if (!p->Paused()) debug.scans.fetch_add(1);
        for (std::size_t i = 0; i < n && i < outs.size(); ++i) {
          PointRef ref;
          if (ParsePoint(outs[i], &ref)) WritePoint(&slave, ref, out[i].value.f);
        }
        return true;
      };
      auto runOnce = [&]() {
        nexus::ctrl::Program* p = store.Current();
        if (p == nullptr) return;
        std::vector<std::string> ins, outs;
        store.Bindings(store.CurrentId(), &ins, &outs);
        runProgram(p, ins, outs);
      };
      while (!g_stop) {
        if (tasks.List().empty()) {
          runOnce();
          std::this_thread::sleep_for(std::chrono::milliseconds(100));
          continue;
        }
        const std::uint64_t now = nowMs();
        const auto due = tasks.Due(now);
        if (due.empty()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
          continue;
        }
        for (const auto& id : due) {
          auto p = store.TaskProgram(id);
          if (p == nullptr) continue;
          std::vector<std::string> ins, outs;
          store.TaskBindings(id, &ins, &outs);
          const std::uint64_t t0 = nowMs();
          runProgram(p.get(), ins, outs);
          if (p->Paused()) tasks.SetPaused(id, true);
          if (!tasks.Complete(id, now, nowMs() - t0)) {
            for (const auto& o : outs) {
              PointRef ref;
              if (ParsePoint(o, &ref)) WritePoint(&slave, ref, 0.0);
            }
          }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
    });
  }

  std::printf("nexus-ctrl-prog listening on 0.0.0.0:%u (token=%s, modbus=%s)\n", server.Port(),
              token.empty() ? "off" : "on", modbusOn ? "on" : "off");
  std::fflush(stdout);
  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);
  while (!g_stop) std::this_thread::sleep_for(std::chrono::milliseconds(200));
  if (ctrlThread.joinable()) ctrlThread.join();
  if (modbusOn) slave.Stop();
  std::string lerr;
  store.SnapshotLocals(&lerr);
  server.Stop();
  return 0;
}
