#include "monitor/sampler.hpp"

#include "procmon/reader.hpp"

#include <algorithm>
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
  const auto pids{procfs::reader::GetProcessIDs()};
  snapshot.processes_.reserve(pids.size());
  for (const auto pid : pids) {
    if (auto stat{procfs::reader::GetProcessStat(pid)}) {
      snapshot.processes_.push_back(
          ProcessSample{.stat=std::move(*stat), .captured_at=std::chrono::steady_clock::now()});
    }
  }
  snapshot.finished_at = std::chrono::steady_clock::now();
  std::ranges::sort(snapshot.processes_, {}, SamplePid);
  return snapshot;
}
}  // namespace procmon
