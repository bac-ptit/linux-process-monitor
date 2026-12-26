cmake_minimum_required(VERSION 3.31)

project(procmon LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(cmake/Validation.cmake)

add_executable(procmon apps/procmon/main.cpp
        src/monitor/resource_report.cpp
        src/monitor/polling_loop.cpp
        src/procfs/reader.cpp
        src/procfs/stat_parser.cpp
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
    src/procfs/stat_parser.cpp
  )
  target_include_directories(procfs_smoke PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src"
  )
  target_compile_features(procfs_smoke PRIVATE cxx_std_26)
  set_target_properties(procfs_smoke PROPERTIES
    CXX_EXTENSIONS OFF
    CXX_STANDARD_REQUIRED ON
  )
  add_test(NAME procfs_smoke COMMAND procfs_smoke)

  add_executable(procfs_stat_parser_test
    tests/unit/stat_parser_test.cpp
    src/procfs/stat_parser.cpp
  )
  target_include_directories(procfs_stat_parser_test PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/src"
  )
  target_compile_features(procfs_stat_parser_test PRIVATE cxx_std_26)
  set_target_properties(procfs_stat_parser_test PROPERTIES
    CXX_EXTENSIONS OFF
    CXX_STANDARD_REQUIRED ON
  )
  add_test(NAME procfs_stat_parser_test COMMAND procfs_stat_parser_test)

  find_package(Python3 QUIET COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME procmon_watch_smoke
      COMMAND "${Python3_EXECUTABLE}"
              "${PROJECT_SOURCE_DIR}/tests/integration/watch_smoke.py"
              "$<TARGET_FILE:procmon>"
    )
    set_tests_properties(procmon_watch_smoke PROPERTIES TIMEOUT 15)
    add_test(NAME procmon_linux_smoke
      COMMAND "${Python3_EXECUTABLE}"
              "${PROJECT_SOURCE_DIR}/tests/integration/linux_smoke.py"
              "$<TARGET_FILE:procmon>"
    )
    set_tests_properties(procmon_linux_smoke PROPERTIES TIMEOUT 20)
  endif()
endif()

# Future additions:
# - procmon_core static library (public headers in include/procmon, private sources in src/)
# - tests/ and benchmarks/ subdirectories with their own dependencies

if(BUILD_TESTING AND PROCMON_GTEST)
  find_package(GTest CONFIG REQUIRED)
  include(GoogleTest)

  add_executable(procfs_unit tests/unit/procfs_test.cpp tests/integration/procfs_linux_test.cpp
    src/procfs/reader.cpp src/procfs/stat_parser.cpp)
  add_executable(monitor_unit tests/unit/monitor_test.cpp
    src/monitor/sampler.cpp src/monitor/process_tree.cpp
    src/monitor/polling_loop.cpp src/metrics/process_metrics.cpp)

  foreach(target IN ITEMS procfs_unit monitor_unit)
    target_include_directories(${target} PRIVATE include src)
    target_compile_features(${target} PRIVATE cxx_std_26)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF CXX_STANDARD_REQUIRED ON)
    target_link_libraries(${target} PRIVATE GTest::gtest_main)
    gtest_discover_tests(${target} DISCOVERY_MODE PRE_TEST)
  endforeach()
endif()

if(PROCMON_FUZZ)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "PROCMON_FUZZ requires Clang with libFuzzer")
  endif()
  add_executable(procfs_fuzz tests/fuzz/procfs_fuzz.cpp src/procfs/reader.cpp
    src/procfs/stat_parser.cpp)
  target_include_directories(procfs_fuzz PRIVATE include src)
  target_compile_features(procfs_fuzz PRIVATE cxx_std_26)
  target_compile_options(procfs_fuzz PRIVATE -fsanitize=fuzzer,address,undefined
    -fno-sanitize-recover=undefined)
  target_link_options(procfs_fuzz PRIVATE -fsanitize=fuzzer,address,undefined
    -fno-sanitize-recover=undefined)
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/corpus")
endif()

if(PROCMON_BENCHMARK)
  add_executable(procmon_benchmark benchmarks/procmon_benchmark.cpp
    src/procfs/reader.cpp src/procfs/stat_parser.cpp src/monitor/sampler.cpp
    src/monitor/process_tree.cpp)
  target_include_directories(procmon_benchmark PRIVATE include src)
  target_compile_features(procmon_benchmark PRIVATE cxx_std_26)
  set_target_properties(procmon_benchmark PROPERTIES CXX_EXTENSIONS OFF CXX_STANDARD_REQUIRED ON)
endif()
