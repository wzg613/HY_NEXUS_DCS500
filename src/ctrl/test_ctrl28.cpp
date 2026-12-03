#include "program_http.h"
#include "program_store.h"
#include "task_runtime.h"

#include <gtest/gtest.h>
#include <cstdlib>

using namespace nexus::ctrl;

TEST(Ctrl28, TaskApiAndPersistence) {
  char tmpl[] = "/tmp/nexus-task-XXXXXX";
  char* dir = mkdtemp(tmpl);
  ASSERT_NE(dir, nullptr);
  const std::string file = std::string(dir) + "/tasks.txt";
  TaskRuntime tasks;
  ProgramStore store;
  ASSERT_TRUE(store.Init(nullptr));
  ProgramHttpServer srv(&store);
  srv.SetTaskRuntime(&tasks, file);
  auto rep = srv.Handle("PUT", "/ctrl/tasks/t1",
                        "{\"name\":\"Task1\",\"periodMs\":50,\"priority\":5,\"watchdogMs\":20}", "");
  EXPECT_EQ(rep.status, 200);
  ASSERT_EQ(tasks.List().size(), 1u);
  rep = srv.Handle("GET", "/ctrl/tasks", "", "");
  EXPECT_NE(rep.body.find("\"id\":\"t1\""), std::string::npos);
  EXPECT_NE(rep.body.find("\"periodMs\":50"), std::string::npos);
  TaskRuntime loaded;
  ASSERT_TRUE(loaded.Load(file));
  ASSERT_EQ(loaded.List().size(), 1u);
  EXPECT_EQ(loaded.List()[0].config.periodMs, 50u);
  rep = srv.Handle("DELETE", "/ctrl/tasks/t1", "", "");
  EXPECT_EQ(rep.status, 200);
  EXPECT_TRUE(tasks.List().empty());
}
