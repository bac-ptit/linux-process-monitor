//
// Created by bac on 12/25/26.
//

#pragma once

#include "procmon/types.hpp"

#include <format>

namespace procmon {
/**
 * @brief Hold the process data and converted metrics needed for a CLI entry.
 * @note The referenced process data must remain alive while this object is
 * used. Empty CPU and resident memory values indicate unavailable metrics.
 */
struct TaskDisplay {
  const procfs::reader::ProcessStat& stat;
  /** CPU usage as a percentage of one logical CPU. This can exceed 100%. */
  std::optional<double> cpu_percent;
  /** Virtual memory in gibibytes (GiB). */
  double virtual_memory_gib;
  /** Resident memory in mebibytes (MiB), when available. */
  std::optional<double> resident_memory_mib;
};
}  // namespace procmon

/** @brief Format a process entry with CPU and memory usage for the CLI. */
template <>
struct std::formatter<procmon::TaskDisplay> {
  /** @brief Accept an empty format specification. */
  static constexpr auto parse(const std::format_parse_context& ctx) {
    return ctx.begin();
  }

  /**
   * @brief Append a labelled summary, displaying unavailable metrics as `N/A`.
   * @return The output iterator after the summary.
   * @note The process name is written verbatim and can contain line breaks.
   */
  static auto format(const procmon::TaskDisplay& task, auto& ctx) {
    return std::format_to(
        ctx.out(),
        "PID: {}\n"
        "Name: {}\n"
        "State: {}\n"
        "Threads: {}\n"
        "CPU usage: {}\n"
        "Virtual memory: {:.1f} GiB\n"
        "Resident memory: {}\n",
        task.stat.pid, task.stat.comm, task.stat.state, task.stat.num_threads,
        task.cpu_percent ? std::format("{:.1f}%", *task.cpu_percent) : "N/A",
        task.virtual_memory_gib,
        task.resident_memory_mib ? std::format("{:.1f} MiB", *task.resident_memory_mib)
                                 : "N/A");
  }
};

/** @brief Format a procfs stat record in its original kernel units. */
template <>
struct std::formatter<procfs::reader::ProcessStat> {
  /** @brief Accept an empty format specification. */
  static constexpr auto parse(const std::format_parse_context& ctx) {
    return ctx.begin();
  }

  /**
   * @brief Append the stat fields, including the raw exit status when present.
   * @return The output iterator after the last field.
   */
  static constexpr auto format(const procfs::reader::ProcessStat& stat, auto& ctx) {
    auto out{
        std::format_to(ctx.out(),
                       "PID: {}\n"
                       "Name: {}\n"
                       "State: {}\n"
                       "Parent PID: {}\n"
                       "Process group: {}\n"
                       "Session: {}\n"
                       "Controlling terminal: {}\n"
                       "Flags: {:#x}\n"
                       "User CPU ticks: {}\n"
                       "System CPU ticks: {}\n"
                       "Threads: {}\n"
                       "Start time (ticks): {}\n"
                       "Virtual memory (bytes): {}\n"
                       "Resident memory (pages): {}\n",
                       stat.pid, stat.comm, stat.state, stat.ppid, stat.pgrp,
                       stat.session, stat.tty_nr, stat.flags, stat.user_ticks,
                       stat.system_ticks, stat.num_threads, stat.start_time_ticks,
                       stat.virtual_memory_bytes, stat.resident_memory_pages),
    };
    if (stat.exit_code) {
      out = std::format_to(out, "Exit status (raw): {}\n", *stat.exit_code);
    }
    return out;
  }
};

/** @brief Format the identity and available metadata of a process. */
template <>
struct std::formatter<procfs::reader::ProcessInfo> {
  /** @brief Accept an empty format specification. */
  static constexpr auto parse(const std::format_parse_context& ctx) {
    return ctx.begin();
  }

  /**
   * @brief Append the PID, name and any available state, arguments and executable.
   * @return The output iterator after the last field.
   */
  static constexpr auto format(const procfs::reader::ProcessInfo& info, auto& ctx) {
    auto out{
        std::format_to(ctx.out(),
                       "PID: {}\n"
                       "Name: {}\n",
                       info.pid, info.name),
    };
    if (info.status) {
      out = std::format_to(out, "State: {}\n", info.status->state);
    }

    if (info.command_line) {
      out = std::format_to(out, "Command line: {}\n", *info.command_line);
    }

    if (info.executable) {
      out = std::format_to(out, "Executable: {}\n", info.executable->native());
    }
    return out;
  }
};
