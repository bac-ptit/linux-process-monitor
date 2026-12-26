#include "procfs/stat_parser.hpp"

#include <iostream>
#include <string>
#include <string_view>

namespace {
constexpr std::string_view kFields25To44{
    " 0 0 0 0 0 0 0 0 0 0"   // Fields 25–34.
    " 0 0 0 0 0 0 0 0 0 0",  // Fields 35–44.
};

/** @brief Build a stat fixture with distinct values for the parsed fields. */
std::string MakeRecord(std::string_view name, std::string_view user_ticks = "123",
                       std::string_view fields45To52 = " 0 0 0 0 0 0 0 256") {
  std::string record{"42 ("};
  record.append(name);
  record.append(") R 7 12 13 34816 -1 4194304");  // Fields 3–9.
  record.append(" 1 2 3 4 ");                     // Fields 10–13.
  record.append(user_ticks);                      // Field 14.
  record.append(" 45 0 0 20 0 3 0 987654");       // Fields 15–22.
  record.append(" 4294967296 32");                // Fields 23–24.
  record.append(kFields25To44);
  record.append(fields45To52);
  record.push_back('\n');
  return record;
}
}  // namespace

int main() {
  using procfs::reader::ParseProcessStat;

  int failures{};
  const auto check{[&failures](bool condition, std::string_view message) {
    if (!condition) {
      std::cerr << "FAIL: " << message << '\n';
      ++failures;
    }
  }};

  const auto stat{ParseProcessStat(MakeRecord("worker"))};
  check(stat && stat->pid == 42 && stat->comm == "worker" && stat->state == 'R' &&
            stat->ppid == 7 && stat->pgrp == 12 && stat->session == 13 && stat->tty_nr == 34816 &&
            stat->flags == 4194304,
        "parse PID, name, state and process relationships");
  check(stat && stat->user_ticks == 123 && stat->system_ticks == 45 && stat->num_threads == 3 &&
            stat->start_time_ticks == 987654 && stat->virtual_memory_bytes == 4294967296ULL &&
            stat->resident_memory_pages == 32 && stat->exit_code == 256,
        "parse CPU ticks, start time, memory units and exit status");

  constexpr std::string_view unusual_name{"worker ) (\njob"};
  const auto unusual{ParseProcessStat(MakeRecord(unusual_name))};
  check(unusual && unusual->comm == unusual_name && unusual->user_ticks == 123,
        "preserve parentheses and newlines in the command name");

  for (const auto tail : {std::string_view{}, std::string_view{" 0 0 0"}}) {
    const auto legacy{ParseProcessStat(MakeRecord("legacy", "123", tail))};
    check(legacy && !legacy->exit_code, "accept historical records without exit status");
  }

  check(!ParseProcessStat("42 (worker) R 7 12\n"), "reject a truncated required prefix");
  check(!ParseProcessStat(MakeRecord("worker", "123", " 0 0 0 0 0 0 0")),
        "reject a modern record missing its exit status");
  check(!ParseProcessStat(MakeRecord("worker", "not-a-number")),
        "reject a non-numeric CPU counter");
  check(!ParseProcessStat(MakeRecord("worker", "18446744073709551616")),
        "reject a CPU counter larger than 64 bits");

  auto missing_newline{MakeRecord("worker")};
  missing_newline.pop_back();
  check(!ParseProcessStat(missing_newline), "reject a record missing its final newline");
  auto embedded_nul{MakeRecord("worker")};
  embedded_nul[4] = '\0';
  check(!ParseProcessStat(embedded_nul), "reject an embedded NUL");
  auto invalid_pid{MakeRecord("worker")};
  invalid_pid.replace(0, 2, "42bad");
  check(!ParseProcessStat(invalid_pid), "reject a PID token with trailing junk");

  return failures == 0 ? 0 : 1;
}
