#include "procmon/reader.hpp"

#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string_view>

/**
 * @brief Check the reader against the running test process and an absent PID.
 * @pre The Linux procfs mount exposes the test process and its executable link.
 * @retval 0 All checks passed.
 * @retval 1 At least one check failed.
 */
int main() {
  using namespace procfs::reader;

  int failures{};
  const auto check{[&failures](bool condition, std::string_view message) {
    if (!condition) {
      std::cerr << "FAIL: " << message << '\n';
      ++failures;
    }
  }};

  const auto pid{getpid()};
  const auto pids{GetProcessIDs()};
  check(std::ranges::find(pids, pid) != pids.end(),
        "PID enumeration includes the test process");

  const auto stat{GetProcessStat(pid)};
  check(stat && stat->pid == pid && stat->ppid == getppid() &&
            stat->num_threads >= 1 && stat->exit_code.has_value(),
        "stat contains the test process identity and fields");

  const auto name{GetProcessName(pid)};
  check(name && stat && !name->empty() && *name == stat->comm,
        "comm and stat agree on the process name");

  const auto status{GetProcessStatus(pid)};
  check(status && name && status->name == *name && !status->state.empty(),
        "status contains the process name and state");

  const auto command_line{GetProcessCommandLine(pid)};
  check(command_line && !command_line->empty() && !command_line->front().empty(),
        "cmdline contains argv[0]");

  const auto executable{GetProcessExecutable(pid)};
  check(executable && executable->is_absolute() &&
            executable->filename() == "procfs_smoke",
        "exe points to the smoke test executable");

  const auto info{GetProcessInfo(pid)};
  check(info && stat && info->pid == pid && info->stat.pid == pid &&
            info->stat.start_time_ticks == stat->start_time_ticks &&
            info->name == info->stat.comm && info->status && command_line &&
            info->command_line == command_line && executable &&
            info->executable == executable,
        "process info combines stat and optional metadata");

  constexpr pid_t missing_pid{-1};
  check(!GetProcessName(missing_pid) && !GetProcessStatus(missing_pid) &&
            !GetProcessStat(missing_pid) &&
            !GetProcessCommandLine(missing_pid) &&
            !GetProcessExecutable(missing_pid) && !GetProcessInfo(missing_pid),
        "readers return no result for a missing PID");

  if (failures == 0) {
    std::cout << "procfs smoke test passed\n";
  }
  return failures == 0 ? 0 : 1;
}
