#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>

#include "procfs/input.hpp"
#include "procfs/stat_parser.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view input{reinterpret_cast<const char*>(data), size};
  static_cast<void>(procfs::reader::ParseProcessStat(input));

  std::istringstream status{std::string{input}};
  static_cast<void>(procfs::reader::detail::ParseProcessStatus(status));
  std::istringstream cmdline{std::string{input}};
  static_cast<void>(procfs::reader::detail::ParseCommandLine(cmdline));
  return 0;
}
