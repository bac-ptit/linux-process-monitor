//
// Created by bac on 12/25/26.
//

#pragma once

#include "procmon/types.hpp"

#include <system_error>

/**
 * @brief Empty reader type.
 * @note The procfs read operations are available in `procfs::reader`.
 */
class Reader {};

/**
 * @brief Read process information from the mounted Linux procfs at `/proc`.
 * @note These operations perform synchronous filesystem I/O and may block.
 */
namespace procfs::reader {
/** @brief Describe how far a scan of the visible procfs records progressed. */
enum class ProcessScanStatus : std::uint8_t { Unavailable, Partial, Complete };

/** @brief PID enumeration with the first reported filesystem error, if any. */
struct ProcessIdScan {
  std::vector<pid_t> pids;
  ProcessScanStatus status{ProcessScanStatus::Unavailable};
  std::error_code error{};
};

/**
 * @brief Enumerate visible process IDs and report filesystem failures.
 * @return An unavailable scan if opening `/proc` fails, a partial scan if
 * traversal or inspection fails, or a complete scan if neither error occurs.
 */
[[nodiscard]] ProcessIdScan ScanProcessIDs();

/**
 * @brief Enumerate visible process IDs from numeric directories in `/proc`.
 * @return The PIDs collected in directory traversal order. If opening
 * `/proc` fails, the result is empty. Directory inspection errors can omit
 * entries, and an iteration error ends the scan with the PIDs already collected.
 * @warning A missing PID does not establish that the process exited.
 */
[[nodiscard]] std::vector<pid_t> GetProcessIDs();

/**
 * @brief Read a process name from `/proc/[pid]/comm`.
 * @param pid Process ID in the mounted procfs.
 * @return The name with its final newline removed. Embedded newlines are
 * preserved.
 * @retval std::nullopt The file could not be read to EOF, contained a NUL
 * byte before EOF, or lacked its terminating newline.
 */
[[nodiscard]] std::optional<std::string> GetProcessName(pid_t pid);

/**
 * @brief Read textual process metadata from `/proc/[pid]/status`.
 * @param pid Process ID in the mounted procfs.
 * @return The parsed name, state and other colon-separated fields. Lines
 * without a colon are skipped.
 * @retval std::nullopt The file could not be read to EOF without an I/O
 * error, or the resulting state was empty.
 */
[[nodiscard]] std::optional<ProcessStatus> GetProcessStatus(pid_t pid);

/**
 * @brief Read process identity and counters from `/proc/[pid]/stat`.
 * @param pid Process ID in the mounted procfs.
 * @return The parsed fields. The exit code is absent for accepted layouts
 * that end before that field.
 * @retval std::nullopt The record could not be read to EOF, contained an
 * embedded NUL, lacked its terminating newline, or failed parsing or PID
 * validation.
 */
[[nodiscard]] std::optional<ProcessStat> GetProcessStat(pid_t pid);

/**
 * @brief Read process arguments from `/proc/[pid]/cmdline`.
 * @param pid Process ID in the mounted procfs.
 * @return The arguments in file order, split on NUL bytes. A readable empty
 * file produces an engaged result with an empty vector.
 * @retval std::nullopt The file could not be read to EOF without an I/O error.
 */
[[nodiscard]] std::optional<std::vector<std::string>> GetProcessCommandLine(pid_t pid);

/**
 * @brief Read the target of the symbolic link at `/proc/[pid]/exe`.
 * @param pid Process ID in the mounted procfs.
 * @return The target path as read from the link.
 * @retval std::nullopt Reading the symbolic link reported an error.
 */
[[nodiscard]] std::optional<std::filesystem::path> GetProcessExecutable(pid_t pid);

/**
 * @brief Collect process details and recheck the process start time.
 * @param pid Process ID in the mounted procfs.
 * @return The latest stat record if the second stat read succeeds and its
 * start time matches the first. In that case, each auxiliary field is
 * included if its read succeeded. Otherwise, the result contains the first
 * stat record and all auxiliary fields are absent.
 * @retval std::nullopt The initial stat read failed.
 * @warning The files are read separately. A matching start time gives
 * evidence of identity without establishing an atomic view of the metadata.
 */
[[nodiscard]] std::optional<ProcessInfo> GetProcessInfo(pid_t pid);
}  // namespace procfs::reader
