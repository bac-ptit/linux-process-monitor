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

namespace procfs::reader {
/** @brief Text fields collected from `/proc/[pid]/status`. */
struct ProcessStatus {
  std::string name;
  std::string state;

  /** @brief Fields other than `Name` and `State`, stored as text. */
  std::map<std::string, std::string> metadata;
};

/**
 * @brief Process identity, scheduler state and counters from `/proc/[pid]/stat`.
 * @note Convert clock ticks to seconds using the rate from `sysconf(_SC_CLK_TCK)`.
 */
struct ProcessStat {
  pid_t pid{};
  /** @brief Kernel command name, which may contain whitespace or newlines. */
  std::string comm;
  /** @brief Single-character process state reported by the kernel. */
  char state{};
  pid_t ppid{};
  pid_t pgrp{};
  pid_t session{};
  /** @brief Encoded device number of the controlling terminal. */
  int tty_nr{};
  /** @brief Kernel process flags as a bit mask. */
  unsigned int flags{};
  /** @brief Cumulative user-mode CPU time, including guest time, in clock ticks. */
  std::uint64_t user_ticks{};
  /** @brief Cumulative kernel-mode CPU time in clock ticks. */
  std::uint64_t system_ticks{};
  /** @brief Number of threads in the process at the time of the read. */
  long num_threads{};
  /** @brief Process start time in clock ticks since boot. */
  std::uint64_t start_time_ticks{};
  /** @brief Virtual address space size in bytes. */
  std::uint64_t virtual_memory_bytes{};
  /** @brief Resident set size in pages. */
  std::int64_t resident_memory_pages{};
  /** @brief Raw kernel exit status, when the accepted stat layout provides it. */
  std::optional<int> exit_code;
};

/**
 * @brief Process statistics with optional metadata from separate procfs reads.
 * @note The reader derives `pid` and `name` from the returned stat record.
 */
struct ProcessInfo {
  pid_t pid{};
  std::string name;
  std::optional<ProcessStatus> status;
  ProcessStat stat;
  std::optional<std::vector<std::string>> command_line;
  std::optional<std::filesystem::path> executable;
};
}  // namespace procfs::reader
