cmake_minimum_required(VERSION 3.31)

project(procmon LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(procmon apps/procmon/main.cpp
        src/monitor/resource_report.cpp
        src/procfs/reader.cpp
        src/monitor/sampler.cpp
        src/monitor/process_tree.cpp
        src/metrics/process_metrics.cpp
        include/procmon/types.hpp
        include/procmon/reader.hpp
        include/procmon/formatter.hpp)

target_compile_features(procmon PRIVATE cxx_std_26)
set_target_properties(procmon PROPERTIES CXX_EXTENSIONS OFF CXX_STANDARD_REQUIRED ON)

target_include_directories(procmon PRIVATE
  "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/src"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(procmon PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wconversion
  )
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(procfs_smoke
    tests/integration/procfs_smoke.cpp
    src/procfs/reader.cpp
  )
  target_include_directories(procfs_smoke PRIVATE "${PROJECT_SOURCE_DIR}/include")
  target_compile_features(procfs_smoke PRIVATE cxx_std_26)
  set_target_properties(procfs_smoke PROPERTIES
    CXX_EXTENSIONS OFF
    CXX_STANDARD_REQUIRED ON
  )
  add_test(NAME procfs_smoke COMMAND procfs_smoke)

  find_package(Python3 QUIET COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME procmon_watch_smoke
      COMMAND "${Python3_EXECUTABLE}"
              "${PROJECT_SOURCE_DIR}/tests/integration/watch_smoke.py"
              "$<TARGET_FILE:procmon>"
    )
    set_tests_properties(procmon_watch_smoke PROPERTIES TIMEOUT 15)
  endif()
endif()

# Future additions:
# - procmon_core static library (public headers in include/procmon, private sources in src/)
# - tests/ and benchmarks/ subdirectories with their own dependencies
