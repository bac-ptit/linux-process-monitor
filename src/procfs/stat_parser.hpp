#pragma once

#include <optional>
#include <string_view>

#include "procmon/types.hpp"

namespace procfs::reader {
/**
 * @brief Parse one Linux procfs stat record without filesystem access.
 * @param content Complete record including its terminating newline.
 * @return Parsed fields from a 52-field record, or from a historical layout
 * with 44 or 47 fields and no exit status.
 * @note Outside the parenthesised command name, fields are separated by spaces.
 * @retval std::nullopt The record lacks a final newline, contains a NUL byte
 * or fails validation of its identity or parsed fields.
 */
[[nodiscard]] std::optional<ProcessStat> ParseProcessStat(std::string_view content);
}  // namespace procfs::reader
