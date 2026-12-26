#include "procmon/reader.hpp"

#include "procfs/input.hpp"
#include "procfs/stat_parser.hpp"

#include <charconv>
#include <filesystem>
#include <format>
#include <fstream>
#include <ranges>
#include <system_error>
#include <utility>

namespace procfs::reader {
namespace {
struct StatusLine {
  std::string text;

  /** @brief Read a whole status line so whitespace in field values is preserved. */
  friend std::istream& operator>>(std::istream& input, StatusLine& line) {
    return std::getline(input, line.text);
  }
};
}  // namespace

ProcessIdScan detail::ScanProcessIDsAt(const std::filesystem::path& directory) {
  using namespace std::filesystem;

  ProcessIdScan scan{};
  std::error_code iteration_error{};
  directory_iterator entry{directory, iteration_error};
  if (iteration_error) {
    scan.error = iteration_error;
    return scan;
  }

  scan.pids.reserve(1000);
  for (const directory_iterator end_entry{}; !iteration_error && entry != end_entry;
       entry.increment(iteration_error)) {
    const auto name{entry->path().filename().native()};
    const auto* const end{name.data() + name.size()};

    pid_t pid{};

    const auto [ptr, ec]{std::from_chars(name.data(), end, pid)};

    if (ec != std::errc{} || ptr != end || pid <= 0) {
      continue;
    }

    std::error_code entry_error{};
    if (entry->is_directory(entry_error)) {
      scan.pids.push_back(pid);
    } else if (entry_error && !scan.error) {
      scan.error = entry_error;
    }
  }

  if (iteration_error && !scan.error) {
    scan.error = iteration_error;
  }
  scan.status = scan.error ? ProcessScanStatus::Partial : ProcessScanStatus::Complete;
  return scan;
}

ProcessIdScan ScanProcessIDs() {
  return detail::ScanProcessIDsAt("/proc");
}

std::vector<pid_t> GetProcessIDs() {
  return ScanProcessIDs().pids;
}

std::optional<std::string> GetProcessName(pid_t pid) {
  const auto path{std::format("/proc/{}/comm", pid)};
  std::ifstream file{path};
  std::string result{};
  if (!std::getline(file, result, '\0') || file.bad() || !file.eof() || !result.ends_with('\n')) {
    return std::nullopt;
  }
  result.pop_back();
  return result;
}

std::optional<ProcessStatus> GetProcessStatus(pid_t pid) {
  const auto path{std::format("/proc/{}/status", pid)};
  std::ifstream file{path};
  return detail::ParseProcessStatus(file);
}

std::optional<ProcessStatus> detail::ParseProcessStatus(std::istream& file) {
  ProcessStatus result{};
  for (const auto& [line] : std::views::istream<StatusLine>(file)) {
    const auto separator{line.find(':')};
    if (separator == std::string::npos) {
      continue;
    }

    auto key{line.substr(0, separator)};
    const auto start{line.find_first_not_of(" \t", separator + 1)};
    if (auto value{start == std::string::npos ? std::string{} : line.substr(start)};
        key == "Name") {
      result.name = std::move(value);
    } else if (key == "State") {
      result.state = std::move(value);
    } else {
      result.metadata.insert_or_assign(std::move(key), std::move(value));
    }
  }

  if (!file.eof() || file.bad() || result.state.empty()) {
    return std::nullopt;
  }
  return result;
}

std::optional<ProcessStat> GetProcessStat(pid_t pid) {
  // Read the entire record because the process name can span lines.
  const auto path{std::format("/proc/{}/stat", pid)};
  std::ifstream file{path};
  std::string contents{};
  if (!std::getline(file, contents, '\0') || file.bad() || !file.eof()) {
    return std::nullopt;
  }

  auto result{ParseProcessStat(contents)};
  if (!result || result->pid != pid) {
    return std::nullopt;
  }
  return result;
}

std::optional<std::vector<std::string>> GetProcessCommandLine(pid_t pid) {
  const auto path{std::format("/proc/{}/cmdline", pid)};
  std::ifstream file{path, std::ios::binary};
  return detail::ParseCommandLine(file);
}

std::optional<std::vector<std::string>> detail::ParseCommandLine(std::istream& file) {
  std::vector<std::string> result{};
  std::string argument{};
  while (std::getline(file, argument, '\0')) {
    result.push_back(argument);
  }
  if (!file.eof() || file.bad()) {
    return std::nullopt;
  }
  return result;
}

std::optional<std::filesystem::path> GetProcessExecutable(pid_t pid) {
  const auto path{std::format("/proc/{}/exe", pid)};
  std::error_code error{};
  auto result{std::filesystem::read_symlink(path, error)};
  if (error) {
    return std::nullopt;
  }
  return result;
}

std::optional<ProcessInfo> GetProcessInfo(pid_t pid) {
  auto stat{GetProcessStat(pid)};
  if (!stat) {
    return std::nullopt;
  }

  auto status{GetProcessStatus(pid)};
  auto command_line{GetProcessCommandLine(pid)};
  auto executable{GetProcessExecutable(pid)};
  auto latest_stat{GetProcessStat(pid)};
  if (latest_stat && latest_stat->start_time_ticks == stat->start_time_ticks) {
    stat = std::move(latest_stat);
  } else {
    // Keep the original stat if the PID can no longer be verified.
    status.reset();
    command_line.reset();
    executable.reset();
  }

  return ProcessInfo{
      .pid = stat->pid,
      .name = stat->comm,
      .status = std::move(status),
      .stat = std::move(*stat),
      .command_line = std::move(command_line),
      .executable = std::move(executable),
  };
}

}  // namespace procfs::reader
