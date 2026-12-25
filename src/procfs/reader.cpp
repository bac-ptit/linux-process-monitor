#include "reader.hpp"

#include <charconv>
#include <filesystem>
#include <format>
#include <fstream>
#include <ranges>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace procfs::reader {
namespace {
struct StatusLine {
  std::string text;

  friend std::istream& operator>>(std::istream& input, StatusLine& line) {
    return std::getline(input, line.text);
  }
};

bool ParseStatIdentity(const std::string& contents, pid_t pid, ProcessStat& result,
                       std::istringstream& fields);
bool ParseStatFields(std::istream& fields, ProcessStat& result);
bool ParseStatExitCode(std::istream& fields, ProcessStat& result);
}  // namespace

std::vector<pid_t> GetProcessIDs() {
  using namespace std::filesystem;

  std::vector<pid_t> pids{};
  pids.reserve(1000);

  std::error_code iteration_error{};
  for (directory_iterator entry{"/proc", iteration_error}, end_entry{};
       !iteration_error && entry != end_entry; entry.increment(iteration_error)) {
    if (std::error_code entry_error{}; !entry->is_directory(entry_error)) {
      continue;
    }

    const auto name{entry->path().filename().native()};
    const auto* const end{name.data() + name.size()};

    pid_t pid{};

    const auto [ptr, ec]{std::from_chars(name.data(), end, pid)};

    if (ec == std::errc{} && ptr == end && pid > 0) {
      pids.push_back(pid);
    }
  }

  return pids;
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
  if (!std::getline(file, contents, '\0') || file.bad() || !file.eof() ||
      !contents.ends_with('\n')) {
    return std::nullopt;
  }

  ProcessStat result{};
  if (std::istringstream fields{}; !ParseStatIdentity(contents, pid, result, fields) ||
                                   !ParseStatFields(fields, result) ||
                                   !ParseStatExitCode(fields, result)) {
    return std::nullopt;
  }
  return result;
}

std::optional<std::vector<std::string>> GetProcessCommandLine(pid_t pid) {
  const auto path{std::format("/proc/{}/cmdline", pid)};
  std::ifstream file{path, std::ios::binary};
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

  return ProcessInfo{.pid = stat->pid,
                     .name = stat->comm,
                     .status = std::move(status),
                     .stat = std::move(*stat),
                     .command_line = std::move(command_line),
                     .executable = std::move(executable)};
}

namespace {
bool ParseStatIdentity(const std::string& contents, pid_t pid, ProcessStat& result,
                       std::istringstream& fields) {
  // The process name can contain spaces, newlines, and closing parentheses.
  const auto name_start{contents.find('(')};
  const auto name_end{contents.rfind(')')};
  if (name_start == std::string::npos || name_end == std::string::npos || name_end <= name_start) {
    return false;
  }

  std::istringstream prefix{contents.substr(0, name_start)};
  if (!(prefix >> result.pid) || result.pid != pid) {
    return false;
  }
  result.comm = contents.substr(name_start + 1, name_end - name_start - 1);
  fields.str(contents.substr(name_end + 1));
  return true;
}

bool ParseStatFields(std::istream& fields, ProcessStat& result) {
  // Read the selected fields after the process name.
  std::string unused{};
  fields >> result.state >> result.ppid >> result.pgrp >> result.session >> result.tty_nr;
  for (int field{8}; field <= 22; ++field) {
    switch (field) {
      case 9:
        fields >> result.flags;
        break;
      case 20:
        fields >> result.num_threads;
        break;
      case 22:
        fields >> result.start_time_ticks;
        break;
      default:
        fields >> unused;
        break;
    }
  }
  return !!fields;
}

bool ParseStatExitCode(std::istream& fields, ProcessStat& result) {
  std::string token{};
  for (int field{23}; field < 52; ++field) {
    if (!(fields >> token)) {
      // Historical layouts ended at field 44 or 47.
      return fields.eof() && !fields.bad() && (field == 45 || field == 48);
    }

    std::string_view digits{token};
    if (digits.starts_with('-')) {
      digits.remove_prefix(1);
    }
    if (digits.empty() || digits.find_first_not_of("0123456789") != std::string_view::npos) {
      return false;
    }
  }

  if (!(fields >> token)) {
    return false;
  }
  int exit_code{};
  const auto* const end{token.data() + token.size()};
  const auto [ptr, error]{std::from_chars(token.data(), end, exit_code)};
  if (error != std::errc{} || ptr != end) {
    return false;
  }
  result.exit_code = exit_code;
  return true;
}
}  // namespace

}  // namespace procfs::reader
