# Nexus DCS 运行内核（独立构建）
# 只包含控制路径：src/ctrl。不依赖 NexusScada 的管理面/驱动/采集。
cmake_minimum_required(VERSION 3.16)
project(nexus_dcs_runtime CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(NEXUS_BUILD_TESTS "Build runtime unit tests" ON)

function(nexus_set_compile_options target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /EHsc)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../src/ctrl ${CMAKE_BINARY_DIR}/ctrl)

if(NEXUS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
