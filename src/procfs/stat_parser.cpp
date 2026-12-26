#include "procfs/stat_parser.hpp"

#include <charconv>
#include <concepts>
#include <system_error>

namespace procfs::reader {
namespace {
bool ParseStatIdentity(std::string_view content, ProcessStat& result, std::string_view& fields);
bool ParseStatFields(std::string_view fields, ProcessStat& result);
}  // namespace

std::optional<ProcessStat> ParseProcessStat(std::string_view content) {
  if (!content.ends_with('\n') || content.contains('\0')) {
    return std::nullopt;
  }
  content.remove_suffix(1);

  ProcessStat result{};
  std::string_view fields{};
  if (!ParseStatIdentity(content, result, fields) || !ParseStatFields(fields, result)) {
    return std::nullopt;
  }
  return result;
}

namespace {
/** @brief Consume one space-delimited field without copying its bytes. */
std::string_view NextField(std::string_view& fields) {
  const auto start{fields.find_first_not_of(' ')};
  if (start == std::string_view::npos) {
    fields = {};
    return {};
  }
  fields.remove_prefix(start);
  const auto token{fields.substr(0, fields.find(' '))};
  fields.remove_prefix(token.size());
  return token;
}

/** @brief Parse an entire decimal token within the destination type's range. */
template <std::integral T>
bool ParseInteger(std::string_view token, T& value) {
  if (token.empty()) {
    return false;
  }
  const auto* end{token.data() + token.size()};
  const auto [ptr, error]{std::from_chars(token.data(), end, value)};
  return error == std::errc{} && ptr == end;
}

/** @brief Locate the parenthesised command name before tokenising numeric fields. */
bool ParseStatIdentity(std::string_view content, ProcessStat& result, std::string_view& fields) {
  // The command name can contain spaces, newlines and parentheses.
  const auto open{content.find('(')};
  const auto close{content.rfind(')')};
  if (open == std::string_view::npos || open == 0 || close == std::string_view::npos ||
      close <= open || close + 1 == content.size() || content[open - 1] != ' ' ||
      content[close + 1] != ' ' || content.starts_with(' ')) {
    return false;
  }

  auto prefix{content.substr(0, open)};
  if (!ParseInteger(NextField(prefix), result.pid) || result.pid <= 0 ||
      !NextField(prefix).empty()) {
    return false;
  }
  result.comm = content.substr(open + 1, close - open - 1);
  fields = content.substr(close + 1);
  return true;
}

/** @brief Validate unretained numeric fields using their procfs sign and width. */
bool ValidateUnusedField(int field, std::string_view token) {
  switch (field) {
    case 8:     // tpgid
    case 38:    // exit_signal
    case 39: {  // processor
      int signed_int{};
      return ParseInteger(token, signed_int);
    }
    case 16:    // cutime
    case 17:    // cstime
    case 18:    // priority
    case 19:    // nice
    case 21:    // itrealvalue
    case 44: {  // cguest_time
      long signed_long{};
      return ParseInteger(token, signed_long);
    }
    case 40:    // rt_priority
    case 41: {  // policy
      unsigned int unsigned_int{};
      return ParseInteger(token, unsigned_int);
    }
    case 42: {  // delayacct_blkio_ticks
      unsigned long long block_io_ticks{};
      return ParseInteger(token, block_io_ticks);
    }
    default: {
      unsigned long unsigned_long{};
      return ParseInteger(token, unsigned_long);
    }
  }
}

/** @brief Validate a numeric field and retain it when used by the monitor. */
bool ParseNumericField(int field, std::string_view token, ProcessStat& result) {
  switch (field) {
    case 4:
      return ParseInteger(token, result.ppid);
    case 5:
      return ParseInteger(token, result.pgrp);
    case 6:
      return ParseInteger(token, result.session);
    case 7:
      return ParseInteger(token, result.tty_nr);
    case 9:
      return ParseInteger(token, result.flags);
    case 14:
      return ParseInteger(token, result.user_ticks);
    case 15:
      return ParseInteger(token, result.system_ticks);
    case 20:
      return ParseInteger(token, result.num_threads);
    case 22:
      return ParseInteger(token, result.start_time_ticks);
    case 23:
      return ParseInteger(token, result.virtual_memory_bytes);
    case 24:
      return ParseInteger(token, result.resident_memory_pages);
    case 52: {
      int exit_code{};
      if (!ParseInteger(token, exit_code)) {
        return false;
      }
      result.exit_code = exit_code;
      return true;
    }
    default:
      return ValidateUnusedField(field, token);
  }
}

/** @brief Parse stored fields and check the syntax of fields the monitor skips. */
bool ParseStatFields(std::string_view fields, ProcessStat& result) {
  const auto state{NextField(fields)};
  // Include the states documented for older kernels as well as current ones.
  constexpr std::string_view valid_states{"RSDZTtWXxKPI"};
  if (state.size() != 1 || !valid_states.contains(state.front())) {
    return false;
  }
  result.state = state.front();

  for (int field{4}; field <= 52; ++field) {
    const auto token{NextField(fields)};
    if (token.empty()) {
      // The two supported historical layouts end at field 44 or 47.
      return field == 45 || field == 48;
    }

    if (!ParseNumericField(field, token, result)) {
      return false;
    }
  }
  return NextField(fields).empty();
}
}  // namespace
}  // namespace procfs::reader
