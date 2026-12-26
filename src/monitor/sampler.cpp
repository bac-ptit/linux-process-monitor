#include "monitor/sampler.hpp"

#include "procmon/reader.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace procmon {
namespace {
/** @brief Select the PID key shared by sorting and binary search. */
pid_t SamplePid(const ProcessSample& sample) {
  return sample.stat.pid;
}
}  // namespace

std::span<const ProcessSample> ProcessSnapshot::Processes() const {
  return processes_;
}

const ProcessSample* ProcessSnapshot::Find(pid_t pid) const {
  const auto found{std::ranges::lower_bound(processes_, pid, {}, SamplePid)};
  return found != processes_.end() && found->stat.pid == pid ? &*found : nullptr;
}

ProcessSnapshot CollectSnapshot() {
  ProcessSnapshot snapshot{};
  snapshot.started_at = std::chrono::steady_clock::now();
  const auto scan{procfs::reader::ScanProcessIDs()};
  snapshot.scan_status = scan.status;
  snapshot.enumeration_error = scan.error;
  snapshot.processes_.reserve(scan.pids.size());
  for (const auto pid : scan.pids) {
    if (auto stat{procfs::reader::GetProcessStat(pid)}) {
      snapshot.processes_.push_back(
          ProcessSample{.stat=std::move(*stat), .captured_at=std::chrono::steady_clock::now()});
    } else {
      ++snapshot.failed_stat_reads;
      snapshot.scan_status = procfs::reader::ProcessScanStatus::Partial;
    }
  }
  snapshot.finished_at = std::chrono::steady_clock::now();
  std::ranges::sort(snapshot.processes_, {}, SamplePid);
  return snapshot;
}

std::vector<ProcessComparison> CompareSnapshots(const ProcessSnapshot& previous,
                                                 const ProcessSnapshot& current) {
  const auto old_samples{previous.Processes()};
  const auto new_samples{current.Processes()};
  auto old{old_samples.begin()};
  auto now{new_samples.begin()};
  std::vector<ProcessComparison> result{};
  result.reserve(std::max(old_samples.size(), new_samples.size()));

  while (old != old_samples.end() && now != new_samples.end()) {
    // Both snapshots are sorted by PID. The smaller PID cannot appear later
    // in the other snapshot, so consume only that sample.
    if (old->stat.pid < now->stat.pid) {
      result.push_back({.pid=old->stat.pid, .observation=ProcessObservation::OnlyInPrevious});
      ++old;
    } else if (now->stat.pid < old->stat.pid) {
      result.push_back({.pid=now->stat.pid, .observation=ProcessObservation::OnlyInCurrent});
      ++now;
    } else {
      // Equal PIDs pair up. Different start times indicate PID reuse, so
      // record the identity change and consume both samples.
      const auto observation{
          old->stat.start_time_ticks == now->stat.start_time_ticks
              ? ProcessObservation::SameIdentity
              : ProcessObservation::IdentityChanged,};
      result.push_back({.pid=now->stat.pid, .observation=observation});
      ++old;
      ++now;
    }
  }
  std::ranges::transform(old, old_samples.end(), std::back_inserter(result),
                         [](const ProcessSample& sample) {
                           return ProcessComparison{
                               .pid = sample.stat.pid,
                               .observation = ProcessObservation::OnlyInPrevious,};
                         });
  std::ranges::transform(now, new_samples.end(), std::back_inserter(result),
                         [](const ProcessSample& sample) {
                           return ProcessComparison{
                               .pid = sample.stat.pid,
                               .observation = ProcessObservation::OnlyInCurrent,};
                         });
  return result;
}
}  // namespace procmon
