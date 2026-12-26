#include "monitor/resource_report.hpp"

#include <poll.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <limits>
#include <optional>
#include <print>
#include <thread>
#include <utility>

#include "metrics/process_metrics.hpp"
#include "monitor/polling_loop.hpp"
#include "monitor/sampler.hpp"
#include "procmon/formatter.hpp"

namespace procmon {
namespace {
using namespace std::chrono_literals;
using procfs::reader::ProcessScanStatus;

volatile sig_atomic_t stop_requested{};

void RequestStop(int) {
  stop_requested = 1;
}

struct WatchInput {
  termios original_mode{};
  struct sigaction original_interrupt{};
  struct sigaction original_terminate{};
  struct sigaction original_pipe{};
  bool restore_terminal{};
  bool restore_interrupt{};
  bool restore_terminate{};
  bool restore_pipe{};

  bool Initialise() {
    stop_requested = 0;
    struct sigaction action{};
    action.sa_handler = RequestStop;
    sigemptyset(&action.sa_mask);
    restore_interrupt = sigaction(SIGINT, &action, &original_interrupt) == 0;
    restore_terminate = sigaction(SIGTERM, &action, &original_terminate) == 0;
    restore_pipe = sigaction(SIGPIPE, &action, &original_pipe) == 0;
    if (!restore_interrupt || !restore_terminate || !restore_pipe) {
      return false;
    }
    if (isatty(STDIN_FILENO) == 0) {
      return true;
    }
    if (tcgetattr(STDIN_FILENO, &original_mode) != 0) {
      return false;
    }

    auto mode{original_mode};
    mode.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    restore_terminal = tcsetattr(STDIN_FILENO, TCSANOW, &mode) == 0;
    return restore_terminal;
  }

  ~WatchInput() {
    if (restore_terminal) {
      tcsetattr(STDIN_FILENO, TCSANOW, &original_mode);
    }
    if (restore_pipe) {
      sigaction(SIGPIPE, &original_pipe, nullptr);
    }
    if (restore_terminate) {
      sigaction(SIGTERM, &original_terminate, nullptr);
    }
    if (restore_interrupt) {
      sigaction(SIGINT, &original_interrupt, nullptr);
    }
  }
};

/**
 * @brief Wait until the next scan or until the user presses q.
 * @note End of input also stops the watch. Short poll timeouts bound the
 * delay if a stop signal arrives just before polling begins.
 */
detail::RefreshAction WaitForRefresh(std::chrono::steady_clock::time_point deadline) {
  while (stop_requested == 0) {
    const auto remaining{
        std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()),
    };
    const auto timeout{std::clamp(remaining, 0ms, 250ms)};
    pollfd input{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
    const auto ready{poll(&input, 1, static_cast<int>(timeout.count()))};
    if (ready < 0 && errno == EINTR) {
      continue;
    }
    if (ready < 0 || ((input.revents & (POLLERR | POLLNVAL)) != 0)) {
      return detail::RefreshAction::InputError;
    }
    if ((input.revents & (POLLIN | POLLHUP)) != 0) {
      char key{};
      const auto bytes_read{read(STDIN_FILENO, &key, 1)};
      if (bytes_read < 0 && errno != EINTR) {
        return detail::RefreshAction::InputError;
      }
      if (bytes_read == 0 || key == 'q') {
        return detail::RefreshAction::Quit;
      }
    }
    if ((stop_requested == 0) && std::chrono::steady_clock::now() >= deadline) {
      return detail::RefreshAction::Refresh;
    }
  }
  return detail::RefreshAction::Quit;
}

/** @brief Print one batch, using earlier samples for CPU usage when available. */
void PrintResourceReport(const ProcessSnapshot& current, const ProcessSnapshot& previous) {
  for (const auto& sample : current.Processes()) {
    const auto* old{previous.Find(sample.stat.pid)};
    const auto cpu{(old != nullptr) ? CalculateCpuPercent(*old, sample) : std::nullopt};
    std::println("{}", TaskDisplay{
                           .stat = sample.stat,
                           .cpu_percent = cpu,
                           .virtual_memory_gib = VirtualMemoryGiB(sample.stat),
                           .resident_memory_mib = ResidentMemoryMiB(sample.stat),
                       });
  }
}

/** @brief Report collection failures separately from the observed process changes. */
void PrintScanStatus(const ProcessSnapshot& snapshot) {
  if (snapshot.scan_status == ProcessScanStatus::Unavailable) {
    std::println(stderr, "Could not enumerate /proc: {}.", snapshot.enumeration_error.message());
    return;
  }
  if (snapshot.enumeration_error) {
    std::println(stderr, "Partial PID enumeration: {}.", snapshot.enumeration_error.message());
  }
  if (snapshot.failed_stat_reads > 0) {
    std::println(stderr, "Partial snapshot: stat could not be read for {} PID(s).",
                 snapshot.failed_stat_reads);
  }
}

/** @brief Report changes in observations without inferring process start or exit. */
void PrintLifecycleObservations(const ProcessSnapshot& previous, const ProcessSnapshot& current) {
  if (previous.scan_status == ProcessScanStatus::Unavailable ||
      current.scan_status == ProcessScanStatus::Unavailable) {
    return;
  }

  for (const auto& [pid, observation] : CompareSnapshots(previous, current)) {
    switch (observation) {
      case ProcessObservation::OnlyInCurrent:
        std::println("Watch: PID {} newly observed{}.", pid,
                     previous.scan_status == ProcessScanStatus::Partial
                         ? " (previous scan incomplete)"
                         : "");
        break;
      case ProcessObservation::OnlyInPrevious:
        std::println(
            "Watch: PID {} no longer observed{}.", pid,
            current.scan_status == ProcessScanStatus::Partial ? " (current scan incomplete)" : "");
        break;
      case ProcessObservation::IdentityChanged:
        std::println("Watch: PID {} has a different process start time.", pid);
        break;
      case ProcessObservation::SameIdentity:
        break;
    }
  }
}

}  // namespace

void PrintResourcesOnce() {
  const auto previous{CollectSnapshot()};
  std::this_thread::sleep_for(100ms);
  PrintResourceReport(CollectSnapshot(), previous);
}

int WatchResources(std::chrono::milliseconds interval) {
  if (interval <= 0ms || interval.count() > std::numeric_limits<int>::max()) {
    std::println(stderr, "Polling interval must be between 1 and {} milliseconds.",
                 std::numeric_limits<int>::max());
    return 1;
  }

  WatchInput input{};
  if (!input.Initialise()) {
    std::println(stderr, "Could not initialise watch input.");
    return 1;
  }

  std::println(stderr, "Refreshing every {} ms. Press q to quit.", interval.count());
  const auto outcome{detail::RunPollingLoop(
      interval, {
                    .collect = CollectSnapshot,
                    .report =
                        [](const ProcessSnapshot& previous, const ProcessSnapshot& current) {
                          PrintScanStatus(current);
                          PrintLifecycleObservations(previous, current);
                          PrintResourceReport(current, previous);
                          return std::fflush(stdout) != EOF;
                        },
                    .wait = WaitForRefresh,
                    .stopping =
                        [] {
                          return stop_requested != 0;
                        },
                })};
  if (outcome == detail::PollingResult::OutputError) {
    std::println(stderr, "Could not write the resource report.");
    return 1;
  }
  if (outcome == detail::PollingResult::InputError) {
    std::println(stderr, "Could not read watch input.");
    return 1;
  }
  return 0;
}

}  // namespace procmon
