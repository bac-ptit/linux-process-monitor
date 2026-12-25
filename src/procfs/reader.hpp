//
// Created by bac on 12/25/26.
//

#pragma once
#include <sys/types.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

class Reader {};

namespace procfs::reader {
struct ProcessStatus {
  std::string name;
  std::string state;
  std::map<std::string, std::string> metadata;
};

struct ProcessStat {
  pid_t pid{};
  std::string comm;
  char state{};
  pid_t ppid{};
  pid_t pgrp{};
  pid_t session{};
  int tty_nr{};
  unsigned int flags{};
  long num_threads{};
  std::uint64_t start_time_ticks{};
  std::optional<int> exit_code;
};

struct ProcessInfo {
  pid_t pid{};
  std::string name;
  std::optional<ProcessStatus> status;
  ProcessStat stat;
  std::optional<std::vector<std::string>> command_line;
  std::optional<std::filesystem::path> executable;
};

[[nodiscard]] std::vector<pid_t> GetProcessIDs();
[[nodiscard]] std::optional<std::string> GetProcessName(pid_t pid);
[[nodiscard]] std::optional<ProcessStatus> GetProcessStatus(pid_t pid);
[[nodiscard]] std::optional<ProcessStat> GetProcessStat(pid_t pid);
[[nodiscard]] std::optional<std::vector<std::string>> GetProcessCommandLine(
    pid_t pid);
[[nodiscard]] std::optional<std::filesystem::path> GetProcessExecutable(
    pid_t pid);
[[nodiscard]] std::optional<ProcessInfo> GetProcessInfo(pid_t pid);
}  // namespace procfs::reader
