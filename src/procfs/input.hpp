#pragma once

#include <iosfwd>

#include "procmon/reader.hpp"

namespace procfs::reader::detail {
/** @brief Enumerate positive PID directories under the supplied procfs root. */
[[nodiscard]] ProcessIdScan ScanProcessIDsAt(const std::filesystem::path& directory);

/**
 * @brief Parse the remaining fields of a procfs status stream.
 * @retval std::nullopt The stream failed before clean EOF, or the state is empty.
 */
[[nodiscard]] std::optional<ProcessStatus> ParseProcessStatus(std::istream& file);

/**
 * @brief Read NUL-separated arguments, preserving empty arguments.
 * @return The arguments in order. An empty stream yields an empty vector.
 * @retval std::nullopt The stream failed before clean EOF.
 */
[[nodiscard]] std::optional<std::vector<std::string>> ParseCommandLine(std::istream& file);
}  // namespace procfs::reader::detail
