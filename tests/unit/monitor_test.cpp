#include <gtest/gtest.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "metrics/process_metrics.hpp"
#include "monitor/polling_loop.hpp"
#include "monitor/process_tree.hpp"
#include "monitor/sampler.hpp"

namespace {
using namespace std::chrono_literals;
using namespace procmon;
using procfs::reader::ProcessScanStatus;
using procfs::reader::ProcessStat;

procfs::reader::ProcessIdScan scan;
std::map<pid_t, ProcessStat> records;

ProcessSnapshot Snapshot(std::vector<ProcessStat> stats) {
  scan = {.pids = {}, .status = ProcessScanStatus::Complete};
  records.clear();
  for (auto& stat : stats) {
    scan.pids.push_back(stat.pid);
    records.emplace(stat.pid, std::move(stat));
  }
  return CollectSnapshot();
}

ProcessStat Stat(pid_t pid, pid_t parent = 0, std::uint64_t start = 1) {
  return {.pid = pid, .comm = "p" + std::to_string(pid), .ppid = parent, .start_time_ticks = start};
}

std::string Tree(const ProcessSnapshot& snapshot) {
  testing::internal::CaptureStdout();
  PrintProcessTree(snapshot);
  return testing::internal::GetCapturedStdout();
}

TEST(SnapshotComparison, OrdersSamplesAndReportsAllIdentityChanges) {
  const auto previous{Snapshot({Stat(5), Stat(3), Stat(1)})};
  const auto current{Snapshot({Stat(6), Stat(3, 0, 9), Stat(1)})};
  ASSERT_EQ(previous.Processes().size(), 3U);
  EXPECT_EQ(previous.Processes()[0].stat.pid, 1);
  EXPECT_EQ(previous.Processes()[2].stat.pid, 5);
  EXPECT_EQ(previous.Find(2), nullptr);
  ASSERT_NE(previous.Find(3), nullptr);
  EXPECT_EQ(previous.Find(3)->stat.pid, 3);
  const auto changes{CompareSnapshots(previous, current)};
  ASSERT_EQ(changes.size(), 4U);
  EXPECT_EQ(changes[0].observation, ProcessObservation::SameIdentity);
  EXPECT_EQ(changes[1].observation, ProcessObservation::IdentityChanged);
  EXPECT_EQ(changes[2].observation, ProcessObservation::OnlyInPrevious);
  EXPECT_EQ(changes[3].observation, ProcessObservation::OnlyInCurrent);
  EXPECT_TRUE(CompareSnapshots(ProcessSnapshot{}, ProcessSnapshot{}).empty());
}

TEST(SnapshotCollection, DistinguishesMissingStatAndUnavailableEnumeration) {
  scan = {.pids = {900}, .status = ProcessScanStatus::Complete};
  records.clear();
  const auto partial{CollectSnapshot()};
  EXPECT_EQ(partial.scan_status, ProcessScanStatus::Partial);
  EXPECT_EQ(partial.failed_stat_reads, 1U);
  EXPECT_TRUE(partial.Processes().empty());
  scan = {.pids = {},
          .status = ProcessScanStatus::Unavailable,
          .error = std::make_error_code(std::errc::permission_denied)};
  const auto unavailable{CollectSnapshot()};
  EXPECT_EQ(unavailable.scan_status, ProcessScanStatus::Unavailable);
  EXPECT_EQ(unavailable.enumeration_error, std::errc::permission_denied);
}

TEST(Metrics, UsesActualElapsedTimeAndAllowsMoreThanOneCpu) {
  const auto hz{sysconf(_SC_CLK_TCK)};
  ASSERT_GT(hz, 0);
  using Clock = std::chrono::steady_clock;
  const ProcessSample old{Stat(42), Clock::time_point{}};
  auto current{old};
  current.captured_at += 2s;
  current.stat.user_ticks = static_cast<std::uint64_t>(hz) * 3;
  current.stat.system_ticks = static_cast<std::uint64_t>(hz);
  const auto usage{CalculateCpuPercent(old, current)};
  ASSERT_TRUE(usage);
  EXPECT_DOUBLE_EQ(*usage, 200.0);
  current.stat.user_ticks = UINT64_MAX;
  current.stat.system_ticks = UINT64_MAX;
  const auto huge{CalculateCpuPercent(old, current)};
  ASSERT_TRUE(huge);
  EXPECT_GT(*huge, 200.0);
}

TEST(Metrics, RejectsInvalidTimeCounterRegressionAndNewIdentities) {
  using Clock = std::chrono::steady_clock;
  ProcessSample old{Stat(42), Clock::time_point{} + 1s};
  old.stat.user_ticks = 3;
  auto current{old};
  EXPECT_FALSE(CalculateCpuPercent(old, current));
  current.captured_at -= 1s;
  EXPECT_FALSE(CalculateCpuPercent(old, current));
  current.captured_at += 2s;
  current.stat.user_ticks = 2;
  EXPECT_FALSE(CalculateCpuPercent(old, current));
  current.stat.user_ticks = 3;
  current.stat.start_time_ticks = 2;
  EXPECT_FALSE(CalculateCpuPercent(old, current));
  current.stat.start_time_ticks = old.stat.start_time_ticks;
  current.stat.pid = 43;
  EXPECT_FALSE(CalculateCpuPercent(old, current));
}

TEST(Metrics, ConvertsBytesAndPagesWithoutAnIntegerProduct) {
  const auto pagesize{sysconf(_SC_PAGESIZE)};
  ASSERT_GT(pagesize, 0);
  auto stat{Stat(42)};
  stat.virtual_memory_bytes = UINT64_C(2) << 30;
  stat.resident_memory_pages = INT64_MAX;
  EXPECT_DOUBLE_EQ(VirtualMemoryGiB(stat), 2.0);
  const auto rss{ResidentMemoryMiB(stat)};
  ASSERT_TRUE(rss);
  EXPECT_DOUBLE_EQ(*rss, static_cast<double>(INT64_MAX) * static_cast<double>(pagesize) / 1048576);
  stat.resident_memory_pages = -1;
  EXPECT_FALSE(ResidentMemoryMiB(stat));
}

TEST(ProcessTree, RendersSortedNestedRootsAndOrphansExactly) {
  EXPECT_EQ(Tree(ProcessSnapshot{}), "");
  EXPECT_EQ(Tree(Snapshot({Stat(1)})), "p1 (1)\n");
  EXPECT_EQ(Tree(Snapshot({Stat(4, 2), Stat(8, 99), Stat(1), Stat(3, 1), Stat(2, 1)})),
            "p1 (1)\n├── p2 (2)\n│   └── p4 (4)\n└── p3 (3)\np8 (8)\n");
}

TEST(ProcessTree, TerminatesOnCyclesAndDeepHierarchies) {
  EXPECT_EQ(Tree(Snapshot({Stat(7, 8), Stat(8, 7), Stat(3, 3)})), "p3 (3)\np7 (7)\n└── p8 (8)\n");
  std::vector<ProcessStat> chain;
  for (pid_t pid{1}; pid <= 512; ++pid) {
    chain.push_back(Stat(pid, pid - 1));
  }
  const auto output{Tree(Snapshot(std::move(chain)))};
  EXPECT_TRUE(output.ends_with("└── p512 (512)\n"));
  EXPECT_EQ(std::ranges::count(output, '\n'), 512);
}

TEST(PollingLoop, ReusesThePreviousSnapshotAndSchedulesFromScanStart) {
  using Clock = std::chrono::steady_clock;
  using procmon::detail::RefreshAction;
  int scans{};
  int waits{};
  const auto status{procmon::detail::RunPollingLoop(
      80ms, {
                .collect =
                    [&] {
                      auto snapshot{Snapshot({Stat(++scans)})};
                      snapshot.started_at = Clock::time_point{} + scans * 100ms;
                      return snapshot;
                    },
                .report =
                    [&](const ProcessSnapshot& previous, const ProcessSnapshot& current) {
                      EXPECT_NE(current.Find(scans), nullptr);
                      if (scans == 1) {
                        EXPECT_EQ(previous.scan_status, ProcessScanStatus::Unavailable);
                      } else {
                        EXPECT_NE(previous.Find(scans - 1), nullptr);
                      }
                      return true;
                    },
                .wait =
                    [&](Clock::time_point deadline) {
                      EXPECT_EQ(deadline, Clock::time_point{} + scans * 100ms + 80ms);
                      return ++waits == 2 ? RefreshAction::Quit : RefreshAction::Refresh;
                    },
                .stopping =
                    [] {
                      return false;
                    },
            })};
  EXPECT_EQ(status, procmon::detail::PollingResult::Stopped);
  EXPECT_EQ(scans, 2);
  EXPECT_EQ(waits, 2);
}

TEST(PollingLoop, ReturnsInputAndOutputErrorsWithoutFurtherCollection) {
  using namespace procmon::detail;
  int scans{};
  int waits{};
  PollingOperations operations{
      .collect =
          [&] {
            ++scans;
            return ProcessSnapshot{};
          },
      .report =
          [](const auto&, const auto&) {
            return false;
          },
      .wait =
          [&](auto) {
            ++waits;
            return RefreshAction::InputError;
          },
      .stopping =
          [] {
            return false;
          },
  };
  EXPECT_EQ(RunPollingLoop(10ms, operations), PollingResult::OutputError);
  EXPECT_EQ(scans, 1);
  EXPECT_EQ(waits, 0);
  operations.report = [](const auto&, const auto&) {
    return true;
  };
  EXPECT_EQ(RunPollingLoop(10ms, operations), PollingResult::InputError);
  EXPECT_EQ(scans, 2);
  EXPECT_EQ(waits, 1);
}
}  // namespace

namespace procfs::reader {
ProcessIdScan ScanProcessIDs() {
  return scan;
}

std::optional<ProcessStat> GetProcessStat(pid_t pid) {
  const auto found{records.find(pid)};
  return found == records.end() ? std::nullopt : std::optional{found->second};
}
}  // namespace procfs::reader
