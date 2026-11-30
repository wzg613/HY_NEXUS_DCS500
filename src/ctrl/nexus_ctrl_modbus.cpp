// 控制器对外 Modbus TCP 从站：nexus-ctrl-modbus [--port 1502]
#include "modbus_slave.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {
volatile std::sig_atomic_t g_stop = 0;
void OnSignal(int) { g_stop = 1; }
}  // namespace

int main(int argc, char** argv) {
  std::uint16_t port = 1502;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
    }
  }
  nexus::ctrl::ModbusTcpSlave slave;
  std::string err;
  if (!slave.Start(port, &err)) {
    std::fprintf(stderr, "start: %s\n", err.c_str());
    return 1;
  }
  std::printf("nexus-ctrl-modbus listening on 0.0.0.0:%u (48 points)\n", slave.Port());
  std::fflush(stdout);
  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);
  while (!g_stop) std::this_thread::sleep_for(std::chrono::milliseconds(200));
  slave.Stop();
  return 0;
}
