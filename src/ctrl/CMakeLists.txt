# B 方案（DCS-lite）：控制站运行时（控制路径专用）。
#
# 刻意**不**依赖 nexus_core / nexus_acquisition / Go 管理面：
# 控制路径只允许单调钟、原子操作与定长内存；任何“顺手复用”都会把
# 管理面的堆分配/锁/日志拖进来（见 docs/dcs/01-接口契约冻结-2026-11-23.md §0）。
add_library(nexus_ctrl STATIC
  io_image.cpp
  cycle_scheduler.cpp
  scan_loop.cpp
  program.cpp
  redundancy.cpp
  lease_net.cpp
  load_gen.cpp
  stc/st_compiler.cpp
  stc/program_package.cpp
  program_store.cpp
  program_http.cpp
  task_runtime.cpp
  modbus_slave.cpp
  eip_adapter.cpp
  eip_point_map.cpp
  eds_pointmap.cpp
  multi_eip_adapter.cpp
  eds_parser.cpp
  eds_slots.cpp
  bus_diagnostics.cpp
  io_gateway.cpp
)

target_include_directories(nexus_ctrl PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:include>
)

nexus_set_compile_options(nexus_ctrl)

# 控制路径硬约束：异常/RTTI 一律关掉（见 docs/dcs/01 契约 §0）。
# 注意：仅对本目标生效；管理面/驱动仍按各自需要编译。
if(NOT MSVC)
  target_compile_options(nexus_ctrl PRIVATE -fno-exceptions -fno-rtti)
endif()

# M1 bench：导出周期/执行直方图 CSV（不参与单元测试目标）。
add_executable(nexus-ctrl-bench bench_cycle.cpp)
target_link_libraries(nexus-ctrl-bench PRIVATE nexus_ctrl)
if(UNIX)
  target_link_libraries(nexus-ctrl-bench PRIVATE pthread)
endif()
nexus_set_compile_options(nexus-ctrl-bench)

# M3 双机骨架：witness 租约服务 + 控制节点（真机联调用）。
add_executable(nexus-ctrl-witness witness_server.cpp lease_net.cpp)
target_link_libraries(nexus-ctrl-witness PRIVATE nexus_ctrl)
nexus_set_compile_options(nexus-ctrl-witness)

# M2 负载生成器：5000 点/目标周期，输出 JSON 摘要 + 逐拍 CSV。
add_executable(nexus-ctrl-load nexus_ctrl_load.cpp)
target_link_libraries(nexus-ctrl-load PRIVATE nexus_ctrl)
if(UNIX)
  target_link_libraries(nexus-ctrl-load PRIVATE pthread)
endif()
nexus_set_compile_options(nexus-ctrl-load)

add_executable(nexus-ctrl-node ctrl_node.cpp)
target_link_libraries(nexus-ctrl-node PRIVATE nexus_ctrl)
if(UNIX)
  target_link_libraries(nexus-ctrl-node PRIVATE pthread)
endif()
nexus_set_compile_options(nexus-ctrl-node)

add_executable(nexus-stc nexus_stc.cpp)
target_link_libraries(nexus-stc PRIVATE nexus_ctrl)
nexus_set_compile_options(nexus-stc)

add_executable(nexus-ctrl-prog nexus_ctrl_prog.cpp)
target_link_libraries(nexus-ctrl-prog PRIVATE nexus_ctrl)
if(UNIX)
  target_link_libraries(nexus-ctrl-prog PRIVATE pthread)
endif()
nexus_set_compile_options(nexus-ctrl-prog)

add_executable(nexus-ctrl-modbus nexus_ctrl_modbus.cpp)
target_link_libraries(nexus-ctrl-modbus PRIVATE nexus_ctrl)
if(UNIX)
  target_link_libraries(nexus-ctrl-modbus PRIVATE pthread)
endif()
nexus_set_compile_options(nexus-ctrl-modbus)
