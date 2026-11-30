#include "eds_parser.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace nexus {
namespace ctrl {
namespace {

std::string Trim(const std::string& s) {
  std::size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b])) != 0) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])) != 0) --e;
  return s.substr(b, e - b);
}

std::string Upper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// 按逗号切分，双引号内的逗号不切；同时去掉每个字段的引号。
std::vector<std::string> SplitFields(const std::string& line) {
  std::vector<std::string> out;
  std::string cur;
  bool quoted = false;
  for (char c : line) {
    if (c == '"') {
      quoted = !quoted;
      continue;
    }
    if (c == ',' && !quoted) {
      out.push_back(Trim(cur));
      cur.clear();
      continue;
    }
    cur.push_back(c);
  }
  out.push_back(Trim(cur));
  return out;
}

std::uint32_t ParseUint(const std::string& s) {
  if (s.empty()) return 0;
  char* end = nullptr;
  const unsigned long v = std::strtoul(s.c_str(), &end, 0);
  if (end == s.c_str()) return 0;
  return static_cast<std::uint32_t>(v);
}

EdsDirection DirectionFromName(const std::string& name) {
  const std::string n = Upper(name);
  if (n.find("CONFIG") != std::string::npos) return EdsDirection::Config;
  if (n.find("INPUT") != std::string::npos) return EdsDirection::Input;
  if (n.find("OUTPUT") != std::string::npos) return EdsDirection::Output;
  return EdsDirection::Unknown;
}

}  // namespace

const char* ToString(EdsDirection direction) noexcept {
  switch (direction) {
    case EdsDirection::Input: return "input";
    case EdsDirection::Output: return "output";
    case EdsDirection::Config: return "config";
    case EdsDirection::Unknown: break;
  }
  return "unknown";
}

std::uint32_t EdsInstanceFromKey(const std::string& key) {
  std::size_t i = 0;
  while (i < key.size() && std::isdigit(static_cast<unsigned char>(key[i])) == 0) ++i;
  return ParseUint(key.substr(i));
}

bool ParseEds(const std::string& text, EdsDevice* out, std::string* error) {
  if (out == nullptr) return false;
  *out = EdsDevice{};
  std::string section;
  std::string statement;
  int lineNo = 0;
  int statementLine = 0;

  auto flush = [&]() -> bool {
    const std::string line = Trim(statement);
    statement.clear();
    if (line.empty()) return true;
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
      if (error != nullptr) {
        *error = "line " + std::to_string(statementLine) + ": missing '='";
      }
      return false;
    }
    const std::string key = Trim(line.substr(0, eq));
    std::string value = Trim(line.substr(eq + 1));
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
      value = value.substr(1, value.size() - 2);
    }
    const std::string sec = Upper(section);

    if (sec == "DEVICE") {
      if (key == "Vendor") out->vendorId = ParseUint(value);
      else if (key == "ProductCode") out->productCode = ParseUint(value);
      else if (key == "ProductName") out->productName = value;
    } else if (sec == "ASSEMBLY" && Upper(key).rfind("ASSEM", 0) == 0) {
      const auto fields = SplitFields(value);
      EdsAssembly a;
      a.instance = EdsInstanceFromKey(key);
      a.name = fields.empty() ? std::string() : fields[0];
      a.sizeBytes = fields.size() > 2 ? ParseUint(fields[2]) : 0;
      a.direction = DirectionFromName(a.name);
      if (a.instance != 0) out->assemblies.push_back(a);
    }
    return true;
  };

  std::size_t pos = 0;
  while (pos <= text.size()) {
    const std::size_t nl = text.find('\n', pos);
    const std::string raw = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    pos = (nl == std::string::npos) ? text.size() + 1 : nl + 1;
    ++lineNo;
    std::string line = raw;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const std::string t = Trim(line);
    if (t.empty() || t[0] == '#') continue;
    if (t[0] == '[') {
      if (!statement.empty() && !flush()) return false;
      const std::size_t close = t.find(']');
      if (close == std::string::npos) {
        if (error != nullptr) *error = "line " + std::to_string(lineNo) + ": bad section";
        return false;
      }
      section = Trim(t.substr(1, close - 1));
      continue;
    }
    if (statement.empty()) statementLine = lineNo;
    if (!statement.empty()) statement.push_back('\n');
    statement += t;

    // EDS 的续行规则：以 ',' 结尾或引号未闭合时继续；否则本行即一条语句。
    int quotes = 0;
    for (char c : t) {
      if (c == '"') ++quotes;
    }
    const bool trailingComma = !t.empty() && t.back() == ',';
    const bool trailingEquals = !t.empty() && t.back() == '=';
    if ((quotes % 2) != 0 || trailingComma || trailingEquals) continue;
    if (!statement.empty() && statement.back() == ';') statement.pop_back();
    if (!flush()) return false;
  }
  if (!statement.empty() && !flush()) return false;
  return true;
}

}  // namespace ctrl
}  // namespace nexus
