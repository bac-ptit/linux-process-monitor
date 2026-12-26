set(PROCMON_INSTRUMENTATION "" CACHE STRING "Validation instrumentation")
if(PROCMON_INSTRUMENTATION STREQUAL "sanitizers")
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer
                      -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined)
elseif(PROCMON_INSTRUMENTATION STREQUAL "coverage")
  add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
  add_link_options(-fprofile-instr-generate)
endif()

option(PROCMON_GTEST "Build the GoogleTest validation suite" OFF)
option(PROCMON_FUZZ "Build the Clang libFuzzer harness" OFF)
option(PROCMON_BENCHMARK "Build the bounded Release benchmark" OFF)
