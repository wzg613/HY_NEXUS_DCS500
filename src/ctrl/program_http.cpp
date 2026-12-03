#include "program_http.h"

#include "stc/program_package.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <cstring>
#include <sstream>
#include <string>

namespace nexus {
namespace ctrl {
namespace {

std::string JsonError(const std::string& code, const std::string& message) {
  return "{\"error\":{\"code\":\"" + code + "\",\"message\":\"" + message + "\"}}";
}

bool ParseIdBody(const std::string& body, std::uint32_t* id) {
  const std::size_t k = body.find("\"id\"");
  if (k == std::string::npos) return false;
  const std::size_t colon = body.find(':', k);
  if (colon == std::string::npos) return false;
  std::size_t i = colon + 1;
  while (i < body.size() && (body[i] == ' ' || body[i] == '"')) ++i;
  std::uint32_t v = 0;
  bool any = false;
  while (i < body.size() && body[i] >= '0' && body[i] <= '9') {
    v = v * 10 + static_cast<std::uint32_t>(body[i] - '0');
    ++i;
    any = true;
  }
  if (!any) return false;
  *id = v;
  return true;
}

bool ParseStringArray(const std::string& body, const std::string& key,
                      std::vector<std::string>* out) {
  const std::size_t k = body.find("\"" + key + "\"");
  if (k == std::string::npos) return false;
  const std::size_t lb = body.find('[', k);
  const std::size_t rb = body.find(']', lb == std::string::npos ? k : lb);
  if (lb == std::string::npos || rb == std::string::npos || rb < lb) return false;
  out->clear();
  std::size_t i = lb + 1;
  while (i < rb) {
    while (i < rb && body[i] != '"') ++i;
    if (i >= rb) break;
    const std::size_t end = body.find('"', i + 1);
    if (end == std::string::npos || end > rb) return false;
    out->push_back(body.substr(i + 1, end - i - 1));
    i = end + 1;
  }
  return true;
}


bool JsonString(const std::string& body, const std::string& key, std::string* out) {
  const std::string pat = "\"" + key + "\"";
  std::size_t p = body.find(pat);
  if (p == std::string::npos) return false;
  p = body.find(':', p + pat.size());
  if (p == std::string::npos) return false;
  ++p;
  while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) ++p;
  if (p >= body.size() || body[p] != '"') return false;
  const std::size_t end = body.find('"', p + 1);
  if (end == std::string::npos) return false;
  *out = body.substr(p + 1, end - p - 1);
  return true;
}

bool JsonNumber(const std::string& body, const std::string& key, double* out) {
  const std::string pat = "\"" + key + "\"";
  std::size_t p = body.find(pat);
  if (p == std::string::npos) return false;
  p = body.find(':', p + pat.size());
  if (p == std::string::npos) return false;
  *out = std::strtod(body.c_str() + p + 1, nullptr);
  return true;
}

bool JsonBool(const std::string& body, const std::string& key, bool* out) {
  const std::string pat = "\"" + key + "\"";
  std::size_t p = body.find(pat);
  if (p == std::string::npos) return false;
  p = body.find(':', p + pat.size());
  if (p == std::string::npos) return false;
  const std::size_t t = body.find("true", p);
  const std::size_t f = body.find("false", p);
  if (t != std::string::npos && (f == std::string::npos || t < f)) { *out = true; return true; }
  if (f != std::string::npos) { *out = false; return true; }
  return false;
}

std::string StateJson(const ProgramStore& store) {
  std::ostringstream os;
  os << "{\"active\":" << store.CurrentId() << ",\"previous\":" << store.PreviousId()
     << ",\"slots\":[";
  const auto infos = store.List();
  for (std::size_t i = 0; i < infos.size(); ++i) {
    const auto& s = infos[i];
    if (i != 0) os << ',';
    os << "{\"id\":" << s.id << ",\"input\":" << s.inputCount << ",\"output\":"
       << s.outputCount << ",\"instr\":" << s.instrCount
       << ",\"active\":" << (s.active ? "true" : "false")
       << ",\"previous\":" << (s.previous ? "true" : "false")
       << ",\"crc\":" << s.crc << '}';
  }
  os << "]}";
  return os.str();
}

}  // namespace

HttpReply ProgramHttpServer::Handle(const std::string& method, const std::string& path,
                                    const std::string& body, const std::string& token) const {
  HttpReply r;
  if (!token_.empty() && token != token_) {
    r.status = 401;
    r.body = JsonError("E_FORBIDDEN", "bad controller token");
    return r;
  }
  if (store_ == nullptr) {
    r.status = 503;
    r.body = JsonError("E_STORE", "program store not ready");
    return r;
  }

  if (method == "GET" && path == "/ctrl/program/state") {
    r.status = 200;
    r.body = StateJson(*store_);
    return r;
  }


  if (method == "GET" && path == "/ctrl/tasks") {
    std::ostringstream os;
    os << "{\"tasks\":[";
    if (tasks_ != nullptr) {
      const auto list = tasks_->List();
      for (std::size_t i = 0; i < list.size(); ++i) {
        if (i) os << ',';
        const auto& t = list[i];
        os << "{\"id\":\"" << t.config.id << "\",\"name\":\"" << t.config.name
           << "\",\"periodMs\":" << t.config.periodMs << ",\"priority\":" << t.config.priority
           << ",\"watchdogMs\":" << t.config.watchdogMs
           << ",\"enabled\":" << (t.config.enabled ? "true" : "false")
           << ",\"paused\":" << (t.paused ? "true" : "false")
           << ",\"fault\":" << (t.fault ? "true" : "false")
           << ",\"executions\":" << t.executions << ",\"overruns\":" << t.overruns
           << ",\"nextDueMs\":" << t.nextDueMs << '}';
      }
    }
    os << "]}";
    r.status = 200; r.body = os.str(); return r;
  }

  if (method == "POST" && path.rfind("/ctrl/tasks/", 0) == 0 &&
      path.size() >= 19 && path.substr(path.size() - 6) == "/reset") {
    if (tasks_ == nullptr) { r.status = 503; r.body = JsonError("E_TASK", "tasks not ready"); return r; }
    const std::string id = path.substr(12, path.size() - 12 - 6);
    const bool ok = tasks_->ResetFault(id, 0);
    r.status = ok ? 200 : 404;
    r.body = ok ? "{\"ok\":true}" : JsonError("E_TASK", "unknown task");
    return r;
  }

  if ((method == "GET" || method == "POST") && path.rfind("/ctrl/tasks/", 0) == 0 &&
      path.size() >= 19 && path.substr(path.size() - 6) == "/debug") {
    if (tasks_ == nullptr) { r.status = 503; r.body = JsonError("E_TASK", "tasks not ready"); return r; }
    const std::string id = path.substr(12, path.size() - 12 - 6);
    const TaskInfo* ti = tasks_->Find(id);
    if (ti == nullptr) { r.status = 404; r.body = JsonError("E_TASK", "unknown task"); return r; }
    auto p = store_->TaskProgram(id);
    if (method == "GET") {
      std::ostringstream os;
      os << "{\"paused\":" << (ti->paused ? "true" : "false")
         << ",\"step\":" << (ti->step ? "true" : "false")
         << ",\"fault\":" << (ti->fault ? "true" : "false")
         << ",\"pc\":" << (p != nullptr ? p->PC() : 0)
         << ",\"breakpoints\":[";
      if (p != nullptr) {
        const auto bps = p->Breakpoints();
        for (std::size_t i = 0; i < bps.size(); ++i) { if (i) os << ','; os << bps[i]; }
      }
      os << "]}";
      r.status = 200; r.body = os.str(); return r;
    }
    std::string action;
    if (!JsonString(body, "action", &action)) { r.status = 400; r.body = JsonError("E_TASK", "action required"); return r; }
    if (action == "pause") { tasks_->SetPaused(id, true); if (p != nullptr) p->RequestPause(); }
    else if (action == "resume") { tasks_->SetPaused(id, false); if (p != nullptr) p->RequestResume(); }
    else if (action == "step") { tasks_->RequestStep(id); if (p != nullptr) p->RequestStep(); }
    else if (action == "break") {
      double pc = 0.0; bool enabled = true;
      if (p == nullptr || !JsonNumber(body, "pc", &pc)) { r.status = 400; r.body = JsonError("E_TASK", "pc required"); return r; }
      JsonBool(body, "enabled", &enabled);
      p->SetBreakpoint(static_cast<std::uint32_t>(pc), enabled);
    } else { r.status = 400; r.body = JsonError("E_TASK", "unknown action"); return r; }
    r.status = 200; r.body = "{\"ok\":true}"; return r;
  }

  if (method == "POST" && path.rfind("/ctrl/tasks/", 0) == 0 && path.size() >= 18 &&
      path.substr(path.size() - 5) == "/load") {
    const std::string id = path.substr(12, path.size() - 12 - 5);
    std::string lerr;
    if (!store_->LoadTaskProgram(id, reinterpret_cast<const std::uint8_t*>(body.data()), body.size(), &lerr)) {
      r.status = 400; r.body = JsonError("E_PACKAGE", lerr); return r;
    }
    r.status = 200; r.body = "{\"ok\":true}"; return r;
  }

  if (method == "POST" && path.rfind("/ctrl/tasks/", 0) == 0 && path.size() >= 22 &&
      path.substr(path.size() - 9) == "/bindings") {
    const std::string id = path.substr(12, path.size() - 12 - 9);
    std::vector<std::string> ins, outs;
    if (!ParseStringArray(body, "inputs", &ins) || !ParseStringArray(body, "outputs", &outs)) {
      r.status = 400; r.body = JsonError("E_BINDING", "inputs/outputs required"); return r;
    }
    std::string berr;
    if (!store_->SetTaskBindings(id, ins, outs, &berr)) {
      r.status = 400; r.body = JsonError("E_BINDING", berr); return r;
    }
    r.status = 200; r.body = "{\"ok\":true}"; return r;
  }

  if (method == "PUT" && path.rfind("/ctrl/tasks/", 0) == 0) {
    if (tasks_ == nullptr) { r.status = 503; r.body = JsonError("E_TASK", "tasks not ready"); return r; }
    const std::string id = path.substr(12);
    TaskConfig cfg;
    cfg.id = id;
    std::string name;
    double period = 0, priority = 10, watchdog = 0;
    bool enabled = true;
    JsonString(body, "name", &name);
    if (!JsonNumber(body, "periodMs", &period) || period < 10) {
      r.status = 400; r.body = JsonError("E_TASK", "periodMs required"); return r;
    }
    JsonNumber(body, "priority", &priority);
    JsonNumber(body, "watchdogMs", &watchdog);
    JsonBool(body, "enabled", &enabled);
    cfg.name = name;
    cfg.periodMs = static_cast<std::uint32_t>(period);
    cfg.priority = static_cast<std::uint32_t>(priority);
    cfg.watchdogMs = static_cast<std::uint32_t>(watchdog);
    cfg.enabled = enabled;
    std::string err;
    const bool exists = tasks_->Find(id) != nullptr;
    const bool ok = exists ? tasks_->UpdateTask(cfg, &err) : tasks_->AddTask(cfg, &err);
    if (ok && !taskFile_.empty()) tasks_->Save(taskFile_);
    r.status = ok ? 200 : 400;
    r.body = ok ? "{\"ok\":true}" : JsonError("E_TASK", err);
    return r;
  }

  if (method == "DELETE" && path.rfind("/ctrl/tasks/", 0) == 0) {
    if (tasks_ == nullptr) { r.status = 503; r.body = JsonError("E_TASK", "tasks not ready"); return r; }
    const bool ok = tasks_->RemoveTask(path.substr(12));
    if (ok && !taskFile_.empty()) tasks_->Save(taskFile_);
    r.status = ok ? 200 : 404;
    r.body = ok ? "{\"ok\":true}" : JsonError("E_TASK", "unknown task");
    return r;
  }

  if (method == "GET" && path == "/ctrl/program/debug") {
    std::ostringstream os;
    Program* p = store_->Current();
    const bool paused = p != nullptr ? p->Paused() : (debug_ != nullptr && debug_->paused.load());
    os << "{\"paused\":" << (paused ? "true" : "false")
       << ",\"scans\":" << (debug_ != nullptr ? debug_->scans.load() : 0)
       << ",\"pc\":" << (p != nullptr ? p->PC() : 0)
       << ",\"breakpoints\":[";
    if (p != nullptr) {
      const auto bps = p->Breakpoints();
      for (std::size_t i = 0; i < bps.size(); ++i) { if (i) os << ','; os << bps[i]; }
    }
    os << "]}";
    r.status = 200; r.body = os.str(); return r;
  }

  if (method == "POST" && path == "/ctrl/program/debug") {
    if (debug_ == nullptr) { r.status = 503; r.body = JsonError("E_DEBUG", "debug not available"); return r; }
    std::string action;
    if (!JsonString(body, "action", &action)) { r.status = 400; r.body = JsonError("E_DEBUG", "action required"); return r; }
    if (action == "break") {
      Program* p = store_->Current();
      double pc = 0.0; bool enabled = true;
      if (p == nullptr || !JsonNumber(body, "pc", &pc)) { r.status = 400; r.body = JsonError("E_DEBUG", "pc required"); return r; }
      JsonBool(body, "enabled", &enabled);
      const bool ok = p->SetBreakpoint(static_cast<std::uint32_t>(pc), enabled);
      if (ok) store_->PersistBreakpoints();
      r.status = ok ? 200 : 400;
      r.body = ok ? "{\"ok\":true}" : JsonError("E_DEBUG", "breakpoint rejected");
      return r;
    }
    Program* p = store_->Current();
    if (action == "pause") { debug_->paused.store(true); if (p != nullptr) p->RequestPause(); }
    else if (action == "resume") { debug_->paused.store(false); debug_->step.store(false); if (p != nullptr) p->RequestResume(); }
    else if (action == "step") { debug_->paused.store(false); debug_->step.store(true); if (p != nullptr) p->RequestStep(); }
    else { r.status = 400; r.body = JsonError("E_DEBUG", "unknown action"); return r; }
    r.status = 200; r.body = "{\"ok\":true}"; return r;
  }

  if (method == "GET" && path == "/ctrl/program/vars") {
    Program* p = store_->Current();
    std::ostringstream os;
    os << "{\"active\":" << store_->CurrentId() << ",\"vars\":[";
    if (p != nullptr) {
      bool first = true;
      for (const auto& v : p->Vars()) {
        if (!first) os << ',';
        first = false;
        double value = 0.0; bool forced = false;
        const bool local = p->VarValue(v.name, &value, &forced);
        os << "{\"name\":\"" << v.name << "\",\"type\":" << static_cast<int>(v.type)
           << ",\"scope\":" << static_cast<int>(v.scope) << ",\"index\":" << v.index
           << ",\"value\":" << (local ? value : 0.0)
           << ",\"writable\":" << (local ? "true" : "false")
           << ",\"forced\":" << (forced ? "true" : "false") << '}';
      }
    }
    os << "]}";
    r.status = 200; r.body = os.str(); return r;
  }

  if (method == "POST" && path == "/ctrl/program/vars") {
    Program* p = store_->Current();
    if (p == nullptr) { r.status = 409; r.body = JsonError("E_PROGRAM", "no active program"); return r; }
    std::string name;
    double value = 0.0;
    bool force = false, clear = false;
    if (!JsonString(body, "name", &name)) { r.status = 400; r.body = JsonError("E_VAR", "name required"); return r; }
    if (JsonBool(body, "clear", &clear) && clear) {
      const bool ok = p->ClearForce(name);
      if (ok) store_->PersistForces();
      r.status = ok ? 200 : 404; r.body = ok ? "{\"ok\":true}" : JsonError("E_VAR", "variable not found");
      return r;
    }
    if (!JsonNumber(body, "value", &value)) { r.status = 400; r.body = JsonError("E_VAR", "value required"); return r; }
    JsonBool(body, "force", &force);
    const bool ok = p->WriteVar(name, value, force);
    if (ok) store_->PersistForces();
    r.status = ok ? 200 : 404;
    r.body = ok ? "{\"ok\":true}" : JsonError("E_VAR", "variable not writable");
    return r;
  }

  if (method == "POST" && path == "/ctrl/program/load") {
    stc::StProgram parsed;
    std::string perr;
    if (!stc::ParseProgramPackage(reinterpret_cast<const std::uint8_t*>(body.data()), body.size(),
                                  &parsed, &perr)) {
      r.status = 400;
      r.body = JsonError("E_PACKAGE", perr);
      return r;
    }
    std::uint32_t id = 0;
    std::string lerr;
    if (!store_->Load(reinterpret_cast<const std::uint8_t*>(body.data()), body.size(), &id,
                      &lerr)) {
      r.status = 400;
      r.body = JsonError("E_PACKAGE", lerr);
      return r;
    }
    r.status = 200;
    std::ostringstream os;
    os << "{\"id\":" << id << ",\"input\":" << parsed.inputCount << ",\"output\":"
       << parsed.outputCount << ",\"local\":" << parsed.localCount << ",\"instr\":"
       << parsed.code.size() << '}';
    r.body = os.str();
    return r;
  }

  if (method == "POST" && path == "/ctrl/program/activate") {
    std::uint32_t id = 0;
    if (!ParseIdBody(body, &id)) {
      r.status = 400;
      r.body = JsonError("E_PACKAGE", "missing id");
      return r;
    }
    std::string err;
    if (!store_->Activate(id, &err)) {
      r.status = 409;
      const std::string code = err.rfind("E_INCOMPATIBLE", 0) == 0 ? "E_INCOMPATIBLE" : "E_STORE";
      r.body = JsonError(code, err);
      return r;
    }
    r.status = 200;
    std::ostringstream os;
    os << "{\"active\":" << store_->CurrentId() << ",\"previous\":" << store_->PreviousId() << '}';
    r.body = os.str();
    return r;
  }

  if (method == "POST" && path == "/ctrl/program/bindings") {
    std::uint32_t id = 0;
    if (!ParseIdBody(body, &id)) {
      r.status = 400;
      r.body = JsonError("E_BINDING", "missing id");
      return r;
    }
    std::vector<std::string> ins, outs;
    if (!ParseStringArray(body, "inputs", &ins) || !ParseStringArray(body, "outputs", &outs)) {
      r.status = 400;
      r.body = JsonError("E_BINDING", "inputs/outputs required");
      return r;
    }
    std::string err;
    if (!store_->SetBindings(id, ins, outs, &err)) {
      r.status = 400;
      r.body = JsonError("E_BINDING", err);
      return r;
    }
    r.status = 200;
    r.body = "{\"ok\":true}";
    return r;
  }

  if (method == "POST" && path == "/ctrl/program/rollback") {
    std::string err;
    if (!store_->Rollback(&err)) {
      r.status = 409;
      r.body = JsonError("E_NO_PREVIOUS", err);
      return r;
    }
    r.status = 200;
    std::ostringstream os;
    os << "{\"active\":" << store_->CurrentId() << ",\"previous\":" << store_->PreviousId() << '}';
    r.body = os.str();
    return r;
  }

  r.status = 404;
  r.body = JsonError("E_NOT_FOUND", "unknown endpoint");
  return r;
}

bool ProgramHttpServer::Start(std::uint16_t port, std::string* error) {
  if (running_.load()) {
    if (error != nullptr) *error = "already running";
    return false;
  }
  listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (listenFd_ < 0) {
    if (error != nullptr) *error = std::string("socket: ") + std::strerror(errno);
    return false;
  }
  int one = 1;
  ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(port);
  if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    if (error != nullptr) *error = std::string("bind: ") + std::strerror(errno);
    ::close(listenFd_);
    listenFd_ = -1;
    return false;
  }
  socklen_t len = sizeof(addr);
  ::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&addr), &len);
  port_ = ntohs(addr.sin_port);
  if (::listen(listenFd_, 8) != 0) {
    if (error != nullptr) *error = std::string("listen: ") + std::strerror(errno);
    ::close(listenFd_);
    listenFd_ = -1;
    return false;
  }
  running_.store(true);
  thread_ = std::thread(&ProgramHttpServer::Loop, this);
  return true;
}

void ProgramHttpServer::Stop() {
  if (!running_.exchange(false)) return;
  if (listenFd_ >= 0) {
    ::shutdown(listenFd_, SHUT_RDWR);
    ::close(listenFd_);
    listenFd_ = -1;
  }
  if (thread_.joinable()) thread_.join();
}

void ProgramHttpServer::Loop() {
  while (running_.load()) {
    const int fd = ::accept(listenFd_, nullptr, nullptr);
    if (fd < 0) {
      if (!running_.load()) break;
      continue;
    }
    ServeConn(fd);
    ::close(fd);
  }
}

void ProgramHttpServer::ServeConn(int fd) {
  std::string buf;
  char tmp[4096];
  std::size_t headerEnd = std::string::npos;
  while ((headerEnd = buf.find("\r\n\r\n")) == std::string::npos) {
    const ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
    if (n <= 0) return;
    buf.append(tmp, static_cast<std::size_t>(n));
    if (buf.size() > 256 * 1024) return;
  }
  const std::string head = buf.substr(0, headerEnd);
  const std::string rest = buf.substr(headerEnd + 4);

  std::istringstream hs(head);
  std::string method, path, version;
  hs >> method >> path >> version;

  std::string token;
  std::size_t contentLength = 0;
  std::string line;
  std::getline(hs, line);  // 请求行剩余
  while (std::getline(hs, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const std::size_t c = line.find(':');
    if (c == std::string::npos) continue;
    std::string name = line.substr(0, c);
    std::string value = line.substr(c + 1);
    while (!value.empty() && value.front() == ' ') value.erase(value.begin());
    for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (name == "content-length") contentLength = static_cast<std::size_t>(std::stoul(value));
    if (name == "x-nexus-ctrl-token") token = value;
  }

  std::string body = rest;
  while (body.size() < contentLength) {
    const ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
    if (n <= 0) break;
    body.append(tmp, static_cast<std::size_t>(n));
  }
  if (body.size() > contentLength) body.resize(contentLength);

  const HttpReply reply = Handle(method, path, body, token);
  std::ostringstream os;
  os << "HTTP/1.1 " << reply.status << " OK\r\n"
     << "Content-Type: application/json\r\n"
     << "Content-Length: " << reply.body.size() << "\r\n"
     << "Connection: close\r\n\r\n"
     << reply.body;
  const std::string out = os.str();
  std::size_t sent = 0;
  while (sent < out.size()) {
    const ssize_t n = ::send(fd, out.data() + sent, out.size() - sent, MSG_NOSIGNAL);
    if (n <= 0) break;
    sent += static_cast<std::size_t>(n);
  }
}

}  // namespace ctrl
}  // namespace nexus
