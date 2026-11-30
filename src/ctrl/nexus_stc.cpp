// M5 第 1 步：ST 子集编译器 CLI（开发/工程站后端用）。
//
// 用法：
//   nexus-stc <file.st>                  编译并打印摘要
//   nexus-stc <file.st> --run 1.0,2.0    编译后执行一次，打印输出
#include "stc/program_package.h"
#include "stc/st_compiler.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace nexus::ctrl;
using namespace nexus::ctrl::stc;

namespace {
std::string JsonEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out.push_back(c);
    }
  }
  return out;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: nexus-stc <file.st> [--run v0,v1,...]\n");
    return 2;
  }
  std::ifstream f(argv[1]);
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 1;
  }
  std::stringstream ss;
  ss << f.rdbuf();

  std::vector<double> runInputs;
  bool run = false;
  bool json = false;
  std::string packagePath;
  for (int i = 2; i < argc; ++i) {
    if (std::string(argv[i]) == "--json") { json = true; continue; }
    if (std::string(argv[i]) == "--package" && i + 1 < argc) { packagePath = argv[++i]; continue; }
    if (std::string(argv[i]) == "--run" && i + 1 < argc) {
      run = true;
      std::string list = argv[++i];
      std::size_t pos = 0;
      while (pos < list.size()) {
        const std::size_t c = list.find(',', pos);
        runInputs.push_back(std::atof(list.substr(pos, c == std::string::npos ? std::string::npos : c - pos).c_str()));
        if (c == std::string::npos) break;
        pos = c + 1;
      }
    }
  }

  StProgram prog;
  std::string err;
  if (!CompileSt(ss.str(), &prog, &err)) {
    if (json) {
      std::printf("{\"ok\":false,\"error\":\"%s\"}\n", JsonEscape(err).c_str());
    } else {
      std::fprintf(stderr, "%s\n", err.c_str());
    }
    return 1;
  }
  if (!packagePath.empty()) {
    std::vector<std::uint8_t> bytes;
    std::string perr;
    if (!SerializeProgram(prog, &bytes, &perr)) {
      if (json) {
        std::printf("{\"ok\":false,\"error\":\"%s\"}\n", JsonEscape(perr).c_str());
      } else {
        std::fprintf(stderr, "%s\n", perr.c_str());
      }
      return 1;
    }
    std::FILE* f = std::fopen(packagePath.c_str(), "wb");
    if (f == nullptr) {
      if (json) std::printf("{\"ok\":false,\"error\":\"cannot write package\"}\n");
      else std::fprintf(stderr, "cannot write %s\n", packagePath.c_str());
      return 1;
    }
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
  }
  if (json) {
    std::printf("{\"ok\":true,\"instructions\":%zu,\"inputs\":%u,\"outputs\":%u,\"locals\":%u}\n",
                prog.code.size(), prog.inputCount, prog.outputCount, prog.localCount);
    return 0;
  }
  std::printf("ok: instructions=%zu inputs=%u outputs=%u locals=%u vars=%zu\n",
              prog.code.size(), prog.inputCount, prog.outputCount, prog.localCount,
              prog.vars.size());
  for (const auto& v : prog.vars) {
    std::printf("  %-16s %-10s %s\n", v.name.c_str(), ToString(v.type),
                v.input ? "input" : (v.local ? "local" : "output"));
  }

  if (run) {
    Program vm;
    std::string lerr;
    if (!vm.LoadWithLocals(prog.code.data(), prog.code.size(), prog.inputCount,
                           prog.outputCount, prog.localCount, &lerr)) {
      std::fprintf(stderr, "load: %s\n", lerr.c_str());
      return 1;
    }
    std::vector<IoEntry> in(prog.inputCount);
    for (std::size_t i = 0; i < in.size(); ++i) {
      in[i] = MakeFloat(static_cast<std::uint32_t>(i + 1),
                        i < runInputs.size() ? runInputs[i] : 0.0, 0);
    }
    IoEntry out[64];
    std::size_t n = 0;
    if (!vm.Exec(in.data(), in.size(), out, 64, &n)) {
      std::fprintf(stderr, "exec fault: %s (steps=%llu)\n", ToString(vm.LastFault()),
                   static_cast<unsigned long long>(vm.LastSteps()));
      return 1;
    }
    for (std::size_t i = 0; i < n; ++i) {
      std::printf("  out[%zu] %s = %g\n", i, prog.vars[prog.inputCount + i].name.c_str(),
                  out[i].value.f);
    }
  }
  return 0;
}
