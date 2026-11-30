// M5：控制器侧 HTTP 程序服务（契约 13 §6）。
#include "program_http.h"
#include "program_store.h"
#include "stc/program_package.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

namespace nexus {
namespace ctrl {
namespace {

std::vector<std::uint8_t> Pack(const char* src) {
  stc::StProgram p;
  std::string err;
  EXPECT_TRUE(stc::CompileSt(src, &p, &err)) << err;
  std::vector<std::uint8_t> bytes;
  EXPECT_TRUE(stc::SerializeProgram(p, &bytes, &err)) << err;
  return bytes;
}

std::uint32_t IdOf(const std::string& json) {
  const std::size_t k = json.find("\"id\":");
  if (k == std::string::npos) return 0;
  return static_cast<std::uint32_t>(std::stoul(json.substr(k + 5)));
}

const char* kPlus = "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := a + 1.0;\nEND_PROGRAM\n";
const char* kTimes = "PROGRAM P\nVAR_INPUT a : REAL; END_VAR\nVAR_OUTPUT y : REAL; END_VAR\ny := a * 2.0;\nEND_PROGRAM\n";

TEST(Ctrl20, LoadActivateStateRollback) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  ProgramHttpServer srv(&store);
  srv.SetToken("tok");

  auto rep = srv.Handle("GET", "/ctrl/program/state", "", "bad");
  EXPECT_EQ(rep.status, 401);

  const auto b1 = Pack(kPlus);
  rep = srv.Handle("POST", "/ctrl/program/load", std::string(b1.begin(), b1.end()), "tok");
  ASSERT_EQ(rep.status, 200) << rep.body;
  const std::uint32_t id1 = IdOf(rep.body);
  EXPECT_EQ(id1, 1u);

  rep = srv.Handle("POST", "/ctrl/program/activate", "{\"id\":\"1\"}", "tok");
  ASSERT_EQ(rep.status, 200) << rep.body;
  EXPECT_NE(rep.body.find("\"active\":1"), std::string::npos);

  const auto b2 = Pack(kTimes);
  rep = srv.Handle("POST", "/ctrl/program/load", std::string(b2.begin(), b2.end()), "tok");
  ASSERT_EQ(rep.status, 200) << rep.body;
  const std::uint32_t id2 = IdOf(rep.body);
  rep = srv.Handle("POST", "/ctrl/program/activate", "{\"id\":\"" + std::to_string(id2) + "\"}", "tok");
  ASSERT_EQ(rep.status, 200) << rep.body;
  EXPECT_NE(rep.body.find("\"previous\":1"), std::string::npos);

  rep = srv.Handle("GET", "/ctrl/program/state", "", "tok");
  ASSERT_EQ(rep.status, 200);
  EXPECT_NE(rep.body.find("\"active\":2"), std::string::npos);
  EXPECT_NE(rep.body.find("\"previous\":1"), std::string::npos);

  rep = srv.Handle("POST", "/ctrl/program/rollback", "", "tok");
  ASSERT_EQ(rep.status, 200) << rep.body;
  EXPECT_NE(rep.body.find("\"active\":1"), std::string::npos);

  rep = srv.Handle("POST", "/ctrl/program/load", "garbage", "tok");
  EXPECT_EQ(rep.status, 400);
  rep = srv.Handle("GET", "/nope", "", "tok");
  EXPECT_EQ(rep.status, 404);
}

TEST(Ctrl20, SocketSmoke) {
  ProgramStore store;
  std::string err;
  ASSERT_TRUE(store.Init(&err));
  ProgramHttpServer srv(&store);
  srv.SetToken("tok");
  ASSERT_TRUE(srv.Start(0, &err)) << err;

  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  ASSERT_GE(fd, 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(srv.Port());
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  ASSERT_EQ(::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);
  const std::string req =
      "GET /ctrl/program/state HTTP/1.1\r\nHost: x\r\nX-Nexus-Ctrl-Token: tok\r\n\r\n";
  ASSERT_EQ(::send(fd, req.data(), req.size(), 0), static_cast<ssize_t>(req.size()));
  char buf[1024];
  const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
  ::close(fd);
  srv.Stop();
  ASSERT_GT(n, 0);
  const std::string resp(buf, static_cast<std::size_t>(n));
  EXPECT_NE(resp.find("HTTP/1.1 200"), std::string::npos) << resp;
  EXPECT_NE(resp.find("\"active\":"), std::string::npos);
}

}  // namespace
}  // namespace ctrl
}  // namespace nexus
