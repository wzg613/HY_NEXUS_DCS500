#include "program_store.h"

#include "stc/program_package.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace nexus {
namespace ctrl {

namespace {
constexpr char kMagic[4] = {'N', 'S', 'P', '1'};
constexpr std::uint32_t kFormatVersion = 1;

bool WriteU32(FILE* f, std::uint32_t v) { return std::fwrite(&v, sizeof(v), 1, f) == 1; }
bool ReadU32(FILE* f, std::uint32_t* v) { return std::fread(v, sizeof(*v), 1, f) == 1; }
}  // namespace

bool ProgramStore::Init(std::string* error) {
  const char* env = std::getenv("NEXUS_PROGRAM_STORE_DIR");
  const std::string dir = env != nullptr ? env : "/var/lib/nexus/programs";
  if (InitAt(dir, error)) return true;
  // 目录不可写（CI/普通用户）时退回内存态，测试与只读环境可用。
  if (error != nullptr) error->clear();
  return InitAt("", nullptr);
}

bool ProgramStore::InitAt(const std::string& dir, std::string* error) {
  if (initialised_) {
    if (error != nullptr) *error = "E_STORE: already initialised";
    return false;
  }
  slots_ = {};
  current_.store(nullptr, std::memory_order_release);
  currentId_.store(0, std::memory_order_release);
  currentIdx_ = -1;
  previousIdx_ = -1;
  nextId_ = 1;
  persistent_ = false;
  dir_.clear();
  if (!dir.empty()) {
    // mkdir -p
    std::string cur;
    for (std::size_t i = 0; i < dir.size(); ++i) {
      cur.push_back(dir[i]);
      if (dir[i] == '/' && cur.size() > 1) {
        ::mkdir(cur.c_str(), 0755);
      }
    }
    if (::mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) {
      if (error != nullptr) {
        *error = std::string("E_STORE: mkdir ") + dir + ": " + std::strerror(errno);
      }
      return false;
    }
    dir_ = dir;
    persistent_ = true;
  }
  initialised_ = true;
  if (!Restore(error)) {
    initialised_ = false;
    return false;
  }
  RestoreVars();
  RestoreForces();
  RestoreBreakpoints();
  RestoreTaskPrograms();
  return true;
}

std::string ProgramStore::BreakpointsPath() const { return dir_ + "/breakpoints.txt"; }

bool ProgramStore::PersistBreakpoints() const {
  if (!persistent_) return true;
  const std::string tmp = BreakpointsPath() + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (f == nullptr) return false;
  Program* p = Current();
  if (p != nullptr) {
    for (auto pc : p->Breakpoints()) {
      std::fprintf(f, "%u %u\n", CurrentId(), pc);
    }
  }
  std::fclose(f);
  return std::rename(tmp.c_str(), BreakpointsPath().c_str()) == 0;
}

bool ProgramStore::RestoreBreakpoints() {
  if (!persistent_) return true;
  FILE* f = std::fopen(BreakpointsPath().c_str(), "rb");
  if (f == nullptr) return errno == ENOENT;
  unsigned id = 0, pc = 0;
  Program* p = Current();
  if (p != nullptr) {
    for (auto old : p->Breakpoints()) p->SetBreakpoint(old, false);
  }
  while (std::fscanf(f, "%u %u", &id, &pc) == 2) {
    if (p != nullptr && id == CurrentId()) p->SetBreakpoint(pc, true);
  }
  std::fclose(f);
  return true;
}

std::string ProgramStore::VarsPath() const { return dir_ + "/vars.txt"; }

bool ProgramStore::PersistVars() const {
  if (!persistent_) return true;
  const std::string tmp = VarsPath() + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (f == nullptr) return false;
  Program* p = Current();
  if (p != nullptr) {
    for (const auto& v : p->Vars()) {
      std::fprintf(f, "%s %d %d %d\n", v.name.c_str(), static_cast<int>(v.type),
                   static_cast<int>(v.scope), static_cast<int>(v.index));
    }
  }
  std::fclose(f);
  return std::rename(tmp.c_str(), VarsPath().c_str()) == 0;
}

bool ProgramStore::RestoreVars() {
  if (!persistent_) return true;
  FILE* f = std::fopen(VarsPath().c_str(), "rb");
  if (f == nullptr) return errno == ENOENT;
  Program* p = Current();
  std::vector<VarInfo> vars;
  char name[256];
  int type = 3, scope = 2, index = 0;
  while (std::fscanf(f, "%255s %d %d %d", name, &type, &scope, &index) == 4) {
    VarInfo v;
    v.name = name;
    v.type = static_cast<std::uint8_t>(type);
    v.scope = static_cast<std::uint8_t>(scope);
    v.index = static_cast<std::uint16_t>(index);
    vars.push_back(v);
  }
  std::fclose(f);
  if (p != nullptr) p->SetVarMeta(vars);
  return true;
}

std::string ProgramStore::ForcePath() const { return dir_ + "/forces.txt"; }

bool ProgramStore::PersistForces() const {
  if (!persistent_) return true;
  const std::string tmp = ForcePath() + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (f == nullptr) return false;
  Program* p = Current();
  if (p != nullptr) {
    for (const auto& fv : p->ForcedVars()) {
      std::fprintf(f, "%s\t%.17g\n", fv.first.c_str(), fv.second);
    }
  }
  std::fclose(f);
  return std::rename(tmp.c_str(), ForcePath().c_str()) == 0;
}

bool ProgramStore::RestoreForces() {
  if (!persistent_) return true;
  FILE* f = std::fopen(ForcePath().c_str(), "rb");
  if (f == nullptr) return errno == ENOENT;
  char name[256];
  double value = 0.0;
  while (std::fscanf(f, "%255s %lf", name, &value) == 2) {
    Program* p = Current();
    if (p != nullptr) p->WriteVar(name, value, true);
  }
  std::fclose(f);
  return true;
}

std::string ProgramStore::StatePath() const { return dir_ + "/programs.db"; }

bool ProgramStore::Persist(std::string* error) {
  if (!persistent_) return true;
  const std::string tmp = StatePath() + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (f == nullptr) {
    if (error != nullptr) *error = std::string("E_STORE: open ") + tmp + ": " + std::strerror(errno);
    return false;
  }
  bool ok = std::fwrite(kMagic, 1, sizeof(kMagic), f) == sizeof(kMagic) &&
            WriteU32(f, kFormatVersion) && WriteU32(f, nextId_) &&
            WriteU32(f, currentId_.load()) && WriteU32(f, previousId_.load());
  std::uint32_t used = 0;
  for (const Slot& s : slots_) used += s.used ? 1 : 0;
  ok = ok && WriteU32(f, used);
  for (const Slot& s : slots_) {
    if (!s.used) continue;
    ok = ok && WriteU32(f, s.id) && WriteU32(f, s.inputCount) && WriteU32(f, s.outputCount) &&
         WriteU32(f, s.localCount) && WriteU32(f, s.instrCount);
    if (ok && s.instrCount > 0) {
      ok = std::fwrite(s.code.data(), sizeof(Instr), s.instrCount, f) == s.instrCount;
    }
    if (!ok) break;
  }
  if (ok) {
    std::fflush(f);
    ::fsync(::fileno(f));
  }
  std::fclose(f);
  if (!ok) {
    ::unlink(tmp.c_str());
    if (error != nullptr) *error = "E_STORE: write failed: " + tmp;
    return false;
  }
  if (::rename(tmp.c_str(), StatePath().c_str()) != 0) {
    ::unlink(tmp.c_str());
    if (error != nullptr) *error = std::string("E_STORE: rename: ") + std::strerror(errno);
    return false;
  }
  return true;
}

bool ProgramStore::Restore(std::string* error) {
  if (!persistent_) return true;
  FILE* f = std::fopen(StatePath().c_str(), "rb");
  if (f == nullptr) {
    if (errno == ENOENT) return true;
    if (error != nullptr) *error = std::string("E_STORE: open state: ") + std::strerror(errno);
    return false;
  }
  char magic[4] = {};
  std::uint32_t version = 0, nextId = 0, activeId = 0, previousId = 0, used = 0;
  bool ok = std::fread(magic, 1, sizeof(magic), f) == sizeof(magic) &&
            std::memcmp(magic, kMagic, sizeof(magic)) == 0 && ReadU32(f, &version) &&
            version == kFormatVersion && ReadU32(f, &nextId) && ReadU32(f, &activeId) &&
            ReadU32(f, &previousId) && ReadU32(f, &used) && used <= kSlots;
  std::size_t restored = 0;
  int activeIdx = -1, previousIdx = -1;
  while (ok && restored < used) {
    std::uint32_t id = 0, in = 0, out = 0, local = 0, instr = 0;
    ok = ReadU32(f, &id) && ReadU32(f, &in) && ReadU32(f, &out) && ReadU32(f, &local) &&
         ReadU32(f, &instr);
    if (!ok || instr > 1024) {
      ok = false;
      break;
    }
    std::vector<Instr> code(instr);
    if (instr > 0 && std::fread(code.data(), sizeof(Instr), instr, f) != instr) {
      ok = false;
      break;
    }
    int idx = -1;
    for (std::size_t i = 0; i < kSlots; ++i) {
      if (!slots_[i].used) {
        idx = static_cast<int>(i);
        break;
      }
    }
    if (idx < 0) {
      ok = false;
      break;
    }
    auto program = std::make_unique<Program>();
    std::string perr;
    if (!program->LoadWithLocals(code.data(), code.size(), in, out, local, &perr)) {
      ok = false;
      break;
    }
    Slot& s = slots_[static_cast<std::size_t>(idx)];
    s.program = std::move(program);
    s.id = id;
    s.inputCount = in;
    s.outputCount = out;
    s.localCount = local;
    s.instrCount = instr;
    s.code = std::move(code);
    s.used = true;
    if (id == activeId) activeIdx = idx;
    if (id == previousId) previousIdx = idx;
    ++restored;
  }
  std::fclose(f);
  if (!ok) {
    slots_ = {};
    if (error != nullptr) *error = "E_STORE: corrupt state file";
    return false;
  }
  currentIdx_ = activeIdx;
  previousIdx_ = previousIdx;
  if (activeIdx >= 0) {
    current_.store(slots_[static_cast<std::size_t>(activeIdx)].program.get(),
                   std::memory_order_release);
  }
  currentId_.store(activeId, std::memory_order_release);
  previousId_.store(previousId, std::memory_order_release);
  nextId_ = nextId > 0 ? nextId : 1;
  return true;
}

int ProgramStore::FindSlot(std::uint32_t id) const {
  for (std::size_t i = 0; i < kSlots; ++i) {
    if (slots_[i].used && slots_[i].id == id) return static_cast<int>(i);
  }
  return -1;
}

int ProgramStore::AllocateSlot(std::string* error) {
  for (std::size_t i = 0; i < kSlots; ++i) {
    if (!slots_[i].used) return static_cast<int>(i);
  }
  for (std::size_t i = 0; i < kSlots; ++i) {
    const int idx = static_cast<int>(i);
    if (idx != currentIdx_ && idx != previousIdx_) {
      slots_[i] = Slot{};
      return idx;
    }
  }
  if (error != nullptr) *error = "E_STORE: no free slot (active/previous pinned)";
  return -1;
}

bool ProgramStore::Load(const std::uint8_t* data, std::size_t size, std::uint32_t* idOut,
                        std::string* error) {
  if (idOut != nullptr) *idOut = 0;
  if (!initialised_) {
    if (error != nullptr) *error = "E_STORE: not initialised";
    return false;
  }
  stc::StProgram parsed;
  std::string perr;
  if (!stc::ParseProgramPackage(data, size, &parsed, &perr)) {
    if (error != nullptr) *error = perr;
    return false;
  }

  std::lock_guard<std::mutex> lock(mu_);
  const int idx = AllocateSlot(error);
  if (idx < 0) return false;
  auto program = std::make_unique<Program>();
  if (!program->LoadWithLocals(parsed.code.data(), parsed.code.size(), parsed.inputCount,
                               parsed.outputCount, parsed.localCount, error)) {
    return false;
  }
  std::vector<VarInfo> meta;
  meta.reserve(parsed.vars.size());
  for (const auto& v : parsed.vars) {
    VarInfo m;
    m.name = v.name;
    m.type = static_cast<std::uint8_t>(v.type);
    m.scope = v.input ? 0 : (v.local ? 2 : 1);
    m.index = static_cast<std::uint16_t>(v.index);
    meta.push_back(m);
  }
  program->SetVarMeta(meta);
  Slot& s = slots_[static_cast<std::size_t>(idx)];
  s.program = std::move(program);
  s.id = nextId_++;
  s.inputCount = parsed.inputCount;
  s.outputCount = parsed.outputCount;
  s.localCount = parsed.localCount;
  s.instrCount = static_cast<std::uint32_t>(parsed.code.size());
  s.code = parsed.code;
  s.retainMask = parsed.retainMask;
  s.program->SetRetainMask(parsed.retainMask);
  s.used = true;
  if (!Persist(error)) {
    s = Slot{};
    return false;
  }
  (void)PersistMasks();
  if (idOut != nullptr) *idOut = s.id;
  return true;
}

bool ProgramStore::Activate(std::uint32_t id, std::string* error) {
  if (!initialised_) {
    if (error != nullptr) *error = "E_STORE: not initialised";
    return false;
  }
  std::lock_guard<std::mutex> lock(mu_);
  const int idx = FindSlot(id);
  if (idx < 0) {
    if (error != nullptr) *error = "E_STORE: unknown program id";
    return false;
  }
  if (currentIdx_ >= 0) {
    const Slot& cur = slots_[static_cast<std::size_t>(currentIdx_)];
    const Slot& next = slots_[static_cast<std::size_t>(idx)];
    if (cur.inputCount != next.inputCount || cur.outputCount != next.outputCount) {
      if (error != nullptr) *error = "E_INCOMPATIBLE: input/output count changed";
      return false;
    }
  }
  previousIdx_ = currentIdx_;
  currentIdx_ = idx;
  current_.store(slots_[static_cast<std::size_t>(idx)].program.get(),
                 std::memory_order_release);
  currentId_.store(id, std::memory_order_release);
  previousId_.store(previousIdx_ >= 0 ? slots_[static_cast<std::size_t>(previousIdx_)].id : 0,
                    std::memory_order_release);
  PersistVars();
  RestoreForces();
  RestoreBreakpoints();
  return Persist(error);
}

bool ProgramStore::Rollback(std::string* error) {
  if (!initialised_) {
    if (error != nullptr) *error = "E_STORE: not initialised";
    return false;
  }
  std::lock_guard<std::mutex> lock(mu_);
  if (previousIdx_ < 0) {
    if (error != nullptr) *error = "E_STORE: no previous program";
    return false;
  }
  const int target = previousIdx_;
  previousIdx_ = currentIdx_;
  currentIdx_ = target;
  current_.store(slots_[static_cast<std::size_t>(target)].program.get(),
                 std::memory_order_release);
  currentId_.store(slots_[static_cast<std::size_t>(target)].id, std::memory_order_release);
  previousId_.store(slots_[static_cast<std::size_t>(previousIdx_)].id, std::memory_order_release);
  return Persist(error);
}

std::vector<ProgramStore::Info> ProgramStore::List() const {
  std::lock_guard<std::mutex> lock(mu_);
  std::vector<Info> out;
  for (std::size_t i = 0; i < kSlots; ++i) {
    if (!slots_[i].used) continue;
    Info info;
    info.id = slots_[i].id;
    info.inputCount = slots_[i].inputCount;
    info.outputCount = slots_[i].outputCount;
    info.instrCount = slots_[i].instrCount;
    info.crc = stc::Crc32(reinterpret_cast<const std::uint8_t*>(slots_[i].code.data()),
                          slots_[i].code.size() * sizeof(Instr));
    info.active = (static_cast<int>(i) == currentIdx_);
    info.previous = (static_cast<int>(i) == previousIdx_);
    out.push_back(info);
  }
  return out;
}


bool ProgramStore::SetBindings(std::uint32_t id, const std::vector<std::string>& inputs,
                               const std::vector<std::string>& outputs, std::string* error) {
  std::lock_guard<std::mutex> lock(mu_);
  const int idx = FindSlot(id);
  if (idx < 0) {
    if (error != nullptr) *error = "E_STORE: unknown program id";
    return false;
  }
  Slot& s = slots_[static_cast<std::size_t>(idx)];
  if (inputs.size() != s.inputCount || outputs.size() != s.outputCount) {
    if (error != nullptr) *error = "E_STORE: binding size mismatch";
    return false;
  }
  s.inputBindings = inputs;
  s.outputBindings = outputs;
  (void)PersistBindings();
  return true;
}

bool ProgramStore::Bindings(std::uint32_t id, std::vector<std::string>* inputs,
                            std::vector<std::string>* outputs) const {
  std::lock_guard<std::mutex> lock(mu_);
  const int idx = FindSlot(id);
  if (idx < 0) return false;
  const Slot& s = slots_[static_cast<std::size_t>(idx)];
  if (inputs != nullptr) *inputs = s.inputBindings;
  if (outputs != nullptr) *outputs = s.outputBindings;
  return true;
}


bool ProgramStore::SnapshotLocals(std::string* error) {
  Program* p = Current();
  if (p == nullptr) return true;
  const std::string path = dir_ + "/locals.bin";
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (f == nullptr) { if (error) *error = "E_LOCALS: open"; return false; }
  const std::uint32_t id = CurrentId();
  const std::uint32_t count = static_cast<std::uint32_t>(p->LocalCount());
  const std::uint32_t maskBytes = (count + 7) / 8;
  std::vector<std::uint8_t> mask(maskBytes, 0);
  for (std::uint32_t i = 0; i < count; ++i) {
    if (p->LocalRetained(i)) mask[i / 8] |= static_cast<std::uint8_t>(1u << (i % 8));
  }
  bool ok = std::fwrite("NXL2", 1, 4, f) == 4 &&
            std::fwrite(&id, sizeof(id), 1, f) == 1 &&
            std::fwrite(&count, sizeof(count), 1, f) == 1 &&
            std::fwrite(&maskBytes, sizeof(maskBytes), 1, f) == 1 &&
            std::fwrite(mask.data(), 1, maskBytes, f) == maskBytes;
  for (std::uint32_t i = 0; ok && i < count; ++i) {
    if (!p->LocalRetained(i)) continue;
    const double v = p->Local(i);
    ok = std::fwrite(&v, sizeof(v), 1, f) == 1;
  }
  if (ok) { std::fflush(f); ::fsync(::fileno(f)); }
  std::fclose(f);
  if (!ok) { ::unlink(tmp.c_str()); if (error) *error = "E_LOCALS: write"; return false; }
  return ::rename(tmp.c_str(), path.c_str()) == 0;
}

bool ProgramStore::RestoreLocals(std::string* error) {
  const std::string path = dir_ + "/locals.bin";
  FILE* f = std::fopen(path.c_str(), "rb");
  if (f == nullptr) { if (errno == ENOENT) return true; if (error) *error = "E_LOCALS: open"; return false; }
  char magic[4] = {};
  std::uint32_t id = 0, count = 0;
  bool ok = std::fread(magic, 1, 4, f) == 4 &&
            std::fread(&id, sizeof(id), 1, f) == 1 &&
            std::fread(&count, sizeof(count), 1, f) == 1;
  Program* p = Current();
  if (!ok || p == nullptr || id != CurrentId() || count != p->LocalCount()) {
    std::fclose(f);
    return true;
  }
  if (std::memcmp(magic, "NXL1", 4) == 0) {
    for (std::uint32_t i = 0; i < count; ++i) {
      double v = 0.0;
      if (std::fread(&v, sizeof(v), 1, f) != 1) break;
      p->SetLocal(i, v);
    }
  } else if (std::memcmp(magic, "NXL2", 4) == 0) {
    std::uint32_t maskBytes = 0;
    if (std::fread(&maskBytes, sizeof(maskBytes), 1, f) != 1 || maskBytes != (count + 7) / 8) {
      std::fclose(f);
      return true;
    }
    std::vector<std::uint8_t> mask(maskBytes, 0);
    if (std::fread(mask.data(), 1, maskBytes, f) != maskBytes) { std::fclose(f); return true; }
    for (std::uint32_t i = 0; i < count; ++i) {
      if ((mask[i / 8] & (1u << (i % 8))) == 0) continue;
      double v = 0.0;
      if (std::fread(&v, sizeof(v), 1, f) != 1) break;
      p->SetLocal(i, v);
    }
  }
  std::fclose(f);
  return true;
}


bool ProgramStore::PersistBindings() const {
  const std::string path = dir_ + "/bindings.txt";
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "w");
  if (f == nullptr) return false;
  for (const Slot& s : slots_) {
    if (!s.used) continue;
    std::fprintf(f, "%u|", s.id);
    for (std::size_t i = 0; i < s.inputBindings.size(); ++i) {
      if (i) std::fputc(',', f);
      std::fputs(s.inputBindings[i].c_str(), f);
    }
    std::fputc('|', f);
    for (std::size_t i = 0; i < s.outputBindings.size(); ++i) {
      if (i) std::fputc(',', f);
      std::fputs(s.outputBindings[i].c_str(), f);
    }
    std::fputc('\n', f);
  }
  std::fflush(f);
  ::fsync(::fileno(f));
  std::fclose(f);
  return ::rename(tmp.c_str(), path.c_str()) == 0;
}

bool ProgramStore::RestoreBindings() {
  const std::string path = dir_ + "/bindings.txt";
  FILE* f = std::fopen(path.c_str(), "r");
  if (f == nullptr) return errno == ENOENT;
  char line[512];
  while (std::fgets(line, sizeof(line), f) != nullptr) {
    std::string text(line);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    const std::size_t p1 = text.find('|');
    if (p1 == std::string::npos) continue;
    const std::size_t p2 = text.find('|', p1 + 1);
    if (p2 == std::string::npos) continue;
    const std::uint32_t id = static_cast<std::uint32_t>(std::strtoul(text.substr(0, p1).c_str(), nullptr, 10));
    auto split = [](const std::string& part) {
      std::vector<std::string> out;
      std::size_t pos = 0;
      while (pos <= part.size()) {
        const std::size_t c = part.find(',', pos);
        out.push_back(part.substr(pos, c == std::string::npos ? std::string::npos : c - pos));
        if (c == std::string::npos) break;
        pos = c + 1;
      }
      return out;
    };
    const std::vector<std::string> ins = split(text.substr(p1 + 1, p2 - p1 - 1));
    const std::vector<std::string> outs = split(text.substr(p2 + 1));
    for (Slot& s : slots_) {
      if (!s.used || s.id != id) continue;
      s.inputBindings = ins;
      s.outputBindings = outs;
    }
  }
  std::fclose(f);
  return true;
}


bool ProgramStore::PersistMasks() const {
  const std::string path = dir_ + "/retain.txt";
  FILE* f = std::fopen((path + ".tmp").c_str(), "w");
  if (f == nullptr) return false;
  for (const Slot& s : slots_) {
    if (!s.used || s.retainMask.empty()) continue;
    std::fprintf(f, "%u ", s.id);
    for (std::uint8_t b : s.retainMask) std::fprintf(f, "%02x", b);
    std::fputc('\n', f);
  }
  std::fclose(f);
  return ::rename((path + ".tmp").c_str(), path.c_str()) == 0;
}

bool ProgramStore::RestoreMasks() {
  FILE* f = std::fopen((dir_ + "/retain.txt").c_str(), "r");
  if (f == nullptr) return errno == ENOENT;
  char line[512];
  while (std::fgets(line, sizeof(line), f) != nullptr) {
    unsigned id = 0;
    char hex[256] = {};
    if (std::sscanf(line, "%u %255s", &id, hex) != 2) continue;
    std::vector<std::uint8_t> mask;
    for (std::size_t i = 0; hex[i] != 0 && hex[i + 1] != 0; i += 2) {
      unsigned v = 0;
      std::sscanf(hex + i, "%2x", &v);
      mask.push_back(static_cast<std::uint8_t>(v));
    }
    for (Slot& s : slots_) {
      if (!s.used || s.id != id) continue;
      s.retainMask = mask;
      s.program->SetRetainMask(mask);
    }
  }
  std::fclose(f);
  return true;
}


bool ProgramStore::LoadTaskProgram(const std::string& taskId, const std::uint8_t* data,
                                   std::size_t size, std::string* error) {
  if (taskId.empty()) { if (error != nullptr) *error = "E_TASK: id required"; return false; }
  stc::StProgram parsed;
  std::string perr;
  if (!stc::ParseProgramPackage(data, size, &parsed, &perr)) {
    if (error != nullptr) *error = perr;
    return false;
  }
  auto program = std::make_shared<Program>();
  if (!program->LoadWithLocals(parsed.code.data(), parsed.code.size(), parsed.inputCount,
                               parsed.outputCount, parsed.localCount, error)) {
    return false;
  }
  std::vector<VarInfo> meta;
  meta.reserve(parsed.vars.size());
  for (const auto& v : parsed.vars) {
    VarInfo m;
    m.name = v.name;
    m.type = static_cast<std::uint8_t>(v.type);
    m.scope = v.input ? 0 : (v.local ? 2 : 1);
    m.index = static_cast<std::uint16_t>(v.index);
    meta.push_back(m);
  }
  program->SetVarMeta(meta);
  program->SetRetainMask(parsed.retainMask);
  std::lock_guard<std::mutex> lock(mu_);
  for (auto& t : taskSlots_) {
    if (t.id == taskId) {
      t.program = program;
      PersistTaskProgram(taskId, data, size);
      return true;
    }
  }
  TaskSlot slot;
  slot.id = taskId;
  slot.program = program;
  taskSlots_.push_back(std::move(slot));
  PersistTaskProgram(taskId, data, size);
  return true;
}

std::string ProgramStore::TaskProgramPath(const std::string& id) const {
  std::string safe;
  for (char c : id) safe += (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') ? c : '_';
  return dir_ + "/task_" + safe + ".nsc";
}

std::string ProgramStore::TaskBindingsPath(const std::string& id) const {
  std::string safe;
  for (char c : id) safe += (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') ? c : '_';
  return dir_ + "/task_" + safe + ".bindings";
}

void ProgramStore::PersistTaskProgram(const std::string& id, const std::uint8_t* data,
                                      std::size_t size) const {
  if (!persistent_ || data == nullptr) return;
  FILE* f = std::fopen(TaskProgramPath(id).c_str(), "wb");
  if (f == nullptr) return;
  std::fwrite(data, 1, size, f);
  std::fclose(f);
}

void ProgramStore::RestoreTaskPrograms() {
  if (!persistent_ || dir_.empty()) return;
  DIR* d = opendir(dir_.c_str());
  if (d == nullptr) return;
  struct dirent* ent = nullptr;
  while ((ent = readdir(d)) != nullptr) {
    const std::string name = ent->d_name;
    if (name.rfind("task_", 0) != 0) continue;
    const std::size_t dot = name.rfind(".nsc");
    if (dot == std::string::npos || dot + 4 != name.size()) continue;
    const std::string id = name.substr(5, dot - 5);
    FILE* f = std::fopen((dir_ + "/" + name).c_str(), "rb");
    if (f == nullptr) continue;
    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(sz > 0 ? sz : 0));
    if (!data.empty()) { if (std::fread(data.data(), 1, data.size(), f) != data.size()) { std::fclose(f); continue; } }
    std::fclose(f);
    std::string err;
    LoadTaskProgram(id, data.data(), data.size(), &err);
    FILE* bf = std::fopen(TaskBindingsPath(id).c_str(), "r");
    if (bf != nullptr) {
      char line[512];
      std::vector<std::string> ins, outs;
      bool inInputs = true;
      while (std::fgets(line, sizeof(line), bf) != nullptr) {
        std::string s(line);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s == "---") { inInputs = false; continue; }
        if (!s.empty()) (inInputs ? ins : outs).push_back(s);
      }
      std::fclose(bf);
      SetTaskBindings(id, ins, outs, &err);
    }
  }
  closedir(d);
}

std::shared_ptr<Program> ProgramStore::TaskProgram(const std::string& taskId) const {
  std::lock_guard<std::mutex> lock(mu_);
  for (const auto& t : taskSlots_) {
    if (t.id == taskId) return t.program;
  }
  return nullptr;
}

bool ProgramStore::SetTaskBindings(const std::string& taskId, const std::vector<std::string>& inputs,
                                   const std::vector<std::string>& outputs, std::string* error) {
  std::lock_guard<std::mutex> lock(mu_);
  for (auto& t : taskSlots_) {
    if (t.id != taskId) continue;
    if (inputs.size() != t.program->InputCount() || outputs.size() != t.program->OutputCount()) {
      if (error != nullptr) *error = "E_BINDING: size mismatch";
      return false;
    }
    t.inputs = inputs;
    t.outputs = outputs;
    FILE* bf = std::fopen(TaskBindingsPath(taskId).c_str(), "w");
    if (bf != nullptr) {
      for (const auto& s : inputs) std::fprintf(bf, "%s\n", s.c_str());
      std::fprintf(bf, "---\n");
      for (const auto& s : outputs) std::fprintf(bf, "%s\n", s.c_str());
      std::fclose(bf);
    }
    return true;
  }
  if (error != nullptr) *error = "E_TASK: unknown task";
  return false;
}

bool ProgramStore::TaskBindings(const std::string& taskId, std::vector<std::string>* inputs,
                                std::vector<std::string>* outputs) const {
  std::lock_guard<std::mutex> lock(mu_);
  for (const auto& t : taskSlots_) {
    if (t.id != taskId) continue;
    if (inputs != nullptr) *inputs = t.inputs;
    if (outputs != nullptr) *outputs = t.outputs;
    return true;
  }
  return false;
}

}  // namespace ctrl
}  // namespace nexus
