#include "modbus_slave.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace nexus {
namespace ctrl {
namespace {

void PutU16(std::uint8_t* p, std::uint16_t v) {
  p[0] = static_cast<std::uint8_t>(v >> 8);
  p[1] = static_cast<std::uint8_t>(v & 0xFF);
}
std::uint16_t GetU16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}
void FloatToRegs(double v, std::uint16_t* regs) {
  const float f = static_cast<float>(v);
  std::uint32_t bits = 0;
  std::memcpy(&bits, &f, sizeof(bits));
  regs[0] = static_cast<std::uint16_t>(bits >> 16);
  regs[1] = static_cast<std::uint16_t>(bits & 0xFFFF);
}
double RegsToFloat(const std::uint16_t* regs) {
  const std::uint32_t bits = (static_cast<std::uint32_t>(regs[0]) << 16) | regs[1];
  float f = 0.0f;
  std::memcpy(&f, &bits, sizeof(f));
  return static_cast<double>(f);
}

}  // namespace

bool ModbusTcpSlave::Start(std::uint16_t port, std::string* error) {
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
  if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
      ::listen(listenFd_, 4) != 0) {
    if (error != nullptr) *error = std::string("bind/listen: ") + std::strerror(errno);
    ::close(listenFd_);
    listenFd_ = -1;
    return false;
  }
  socklen_t len = sizeof(addr);
  ::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&addr), &len);
  port_ = ntohs(addr.sin_port);
  running_.store(true);
  thread_ = std::thread(&ModbusTcpSlave::Loop, this);
  return true;
}

void ModbusTcpSlave::Stop() {
  if (!running_.exchange(false)) return;
  if (listenFd_ >= 0) {
    ::shutdown(listenFd_, SHUT_RDWR);
    ::close(listenFd_);
    listenFd_ = -1;
  }
  if (thread_.joinable()) thread_.join();
}

void ModbusTcpSlave::SetDi(std::size_t i, bool on) {
  if (i >= kDiCount) return;
  std::lock_guard<std::mutex> lock(mu_);
  di_[i] = on;
}
void ModbusTcpSlave::SetDo(std::size_t i, bool on) {
  if (i >= kDoCount) return;
  std::lock_guard<std::mutex> lock(mu_);
  do_[i] = on;
}

bool ModbusTcpSlave::Di(std::size_t i) const {
  if (i >= kDiCount) return false;
  std::lock_guard<std::mutex> lock(mu_);
  return di_[i];
}
void ModbusTcpSlave::SetAi(std::size_t i, double v) {
  if (i >= kAiCount) return;
  std::lock_guard<std::mutex> lock(mu_);
  ai_[i] = v;
}
double ModbusTcpSlave::Ai(std::size_t i) const {
  if (i >= kAiCount) return 0.0;
  std::lock_guard<std::mutex> lock(mu_);
  return ai_[i];
}
void ModbusTcpSlave::SetAo(std::size_t i, double v) {
  if (i >= kAoCount) return;
  std::lock_guard<std::mutex> lock(mu_);
  ao_[i] = v;
}
double ModbusTcpSlave::Ao(std::size_t i) const {
  if (i >= kAoCount) return 0.0;
  std::lock_guard<std::mutex> lock(mu_);
  return ao_[i];
}
bool ModbusTcpSlave::Do(std::size_t i) const {
  if (i >= kDoCount) return false;
  std::lock_guard<std::mutex> lock(mu_);
  return do_[i];
}

int ModbusTcpSlave::HandlePdu(const std::uint8_t* pdu, std::size_t len, std::uint8_t* out,
                              std::size_t outCap) {
  if (len < 1 || outCap < 2) return 0;
  const std::uint8_t fc = pdu[0];
  auto exception = [&](std::uint8_t code) -> int {
    if (outCap < 2) return 0;
    out[0] = static_cast<std::uint8_t>(fc | 0x80);
    out[1] = code;
    return 2;
  };

  std::lock_guard<std::mutex> lock(mu_);
  std::uint16_t aiRegs[16];
  std::uint16_t aoRegs[16];
  for (std::size_t i = 0; i < kAiCount; ++i) FloatToRegs(ai_[i], aiRegs + 2 * i);
  for (std::size_t i = 0; i < kAoCount; ++i) FloatToRegs(ao_[i], aoRegs + 2 * i);

  switch (fc) {
    case 1: {  // read coils
      if (len < 5) return exception(3);
      const std::uint16_t start = GetU16(pdu + 1);
      const std::uint16_t qty = GetU16(pdu + 3);
      if (qty == 0 || qty > 2000 || start + qty > 32) return exception(2);
      const std::size_t bytes = (qty + 7) / 8;
      if (outCap < 2 + bytes) return 0;
      out[0] = fc;
      out[1] = static_cast<std::uint8_t>(bytes);
      for (std::size_t i = 0; i < bytes; ++i) out[2 + i] = 0;
      for (std::size_t i = 0; i < qty; ++i) {
        const std::uint16_t bit = static_cast<std::uint16_t>(start + i);
        bool v = false;
        if (bit < 16) v = di_[bit];
        else if (bit < 32) v = do_[bit - 16];
        if (v) out[2 + i / 8] |= static_cast<std::uint8_t>(1u << (i % 8));
      }
      return static_cast<int>(2 + bytes);
    }
    case 3: {  // read holding (AO)
      if (len < 5) return exception(3);
      const std::uint16_t start = GetU16(pdu + 1);
      const std::uint16_t qty = GetU16(pdu + 3);
      if (qty == 0 || qty > 125 || start + qty > 16) return exception(2);
      if (outCap < 2 + 2u * qty) return 0;
      out[0] = fc;
      out[1] = static_cast<std::uint8_t>(qty * 2);
      for (std::size_t i = 0; i < qty; ++i) PutU16(out + 2 + 2 * i, aoRegs[start + i]);
      return static_cast<int>(2 + 2 * qty);
    }
    case 4: {  // read input (AI)
      if (len < 5) return exception(3);
      const std::uint16_t start = GetU16(pdu + 1);
      const std::uint16_t qty = GetU16(pdu + 3);
      if (qty == 0 || qty > 125 || start + qty > 16) return exception(2);
      if (outCap < 2 + 2u * qty) return 0;
      out[0] = fc;
      out[1] = static_cast<std::uint8_t>(qty * 2);
      for (std::size_t i = 0; i < qty; ++i) PutU16(out + 2 + 2 * i, aiRegs[start + i]);
      return static_cast<int>(2 + 2 * qty);
    }
    case 5: {  // write single coil
      if (len < 5) return exception(3);
      const std::uint16_t addr = GetU16(pdu + 1);
      const std::uint16_t value = GetU16(pdu + 3);
      if (addr < 16) return exception(2);  // DI 只读
      if (addr >= 32) return exception(2);
      do_[addr - 16] = (value == 0xFF00);
      if (outCap < 5) return 0;
      std::memcpy(out, pdu, 5);
      return 5;
    }
    case 6: {  // write single register (AO 的一个字)
      if (len < 5) return exception(3);
      const std::uint16_t addr = GetU16(pdu + 1);
      const std::uint16_t value = GetU16(pdu + 3);
      if (addr >= 16) return exception(2);
      aoRegs[addr] = value;
      const std::size_t point = addr / 2;
      ao_[point] = RegsToFloat(aoRegs + 2 * point);
      if (aoHandler_) aoHandler_(point, ao_[point]);
      if (outCap < 5) return 0;
      std::memcpy(out, pdu, 5);
      return 5;
    }
    case 16: {  // write multiple registers
      if (len < 6) return exception(3);
      const std::uint16_t start = GetU16(pdu + 1);
      const std::uint16_t qty = GetU16(pdu + 3);
      const std::uint8_t bytes = pdu[5];
      if (qty == 0 || qty > 123 || start + qty > 16 || bytes != qty * 2 ||
          len < 6u + bytes) {
        return exception(3);
      }
      for (std::size_t i = 0; i < qty; ++i) aoRegs[start + i] = GetU16(pdu + 6 + 2 * i);
      for (std::size_t p = 0; p < kAoCount; ++p) {
        const double v = RegsToFloat(aoRegs + 2 * p);
        if (v != ao_[p]) {
          ao_[p] = v;
          if (aoHandler_) aoHandler_(p, v);
        }
      }
      if (outCap < 5) return 0;
      out[0] = fc;
      PutU16(out + 1, start);
      PutU16(out + 3, qty);
      return 5;
    }
    default:
      return exception(1);
  }
}

void ModbusTcpSlave::Loop() {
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

void ModbusTcpSlave::ServeConn(int fd) {
  for (;;) {
    std::uint8_t header[7];
    std::size_t got = 0;
    while (got < sizeof(header)) {
      const ssize_t n = ::recv(fd, header + got, sizeof(header) - got, 0);
      if (n <= 0) return;
      got += static_cast<std::size_t>(n);
    }
    const std::uint16_t length = GetU16(header + 4);
    if (length < 2 || length > 260) return;
    std::uint8_t pdu[260];
    std::size_t pduLen = length - 1;
    got = 0;
    while (got < pduLen) {
      const ssize_t n = ::recv(fd, pdu + got, pduLen - got, 0);
      if (n <= 0) return;
      got += static_cast<std::size_t>(n);
    }
    std::uint8_t resp[300];
    const int respLen = HandlePdu(pdu, pduLen, resp, sizeof(resp));
    if (respLen <= 0) return;
    std::uint8_t out[300];
    out[0] = header[0];
    out[1] = header[1];
    out[2] = 0;
    out[3] = 0;
    PutU16(out + 4, static_cast<std::uint16_t>(respLen + 1));
    out[6] = header[6];
    std::memcpy(out + 7, resp, static_cast<std::size_t>(respLen));
    const std::size_t total = 7 + static_cast<std::size_t>(respLen);
    std::size_t sent = 0;
    while (sent < total) {
      const ssize_t n = ::send(fd, out + sent, total - sent, MSG_NOSIGNAL);
      if (n <= 0) return;
      sent += static_cast<std::size_t>(n);
    }
  }
}

}  // namespace ctrl
}  // namespace nexus
