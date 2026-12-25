cmake_minimum_required(VERSION 3.31)

project(procmon LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(procmon apps/procmon/main.cpp)

target_compile_features(procmon PRIVATE cxx_std_26)
set_target_properties(procmon PROPERTIES CXX_EXTENSIONS OFF CXX_STANDARD_REQUIRED ON)

target_include_directories(procmon PRIVATE "${PROJECT_SOURCE_DIR}/include")

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(procmon PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wconversion
  )
endif()

# Future additions:
# - procmon_core static library (public headers in include/procmon, private sources in src/)
# - tests/ and benchmarks/ subdirectories with their own dependencies
