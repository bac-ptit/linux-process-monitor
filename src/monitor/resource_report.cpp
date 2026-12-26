#include "monitor/resource_report.hpp"

#include "metrics/process_metrics.hpp"
#include "monitor/sampler.hpp"
#include "procmon/formatter.hpp"

#include <chrono>
#include <optional>
#include <print>
#include <thread>

namespace procmon {
namespace {
using namespace std::chrono_literals;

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

}  // namespace

void PrintResourcesOnce() {
  const auto previous{CollectSnapshot()};
  std::this_thread::sleep_for(100ms);
  PrintResourceReport(CollectSnapshot(), previous);
}

}  // namespace procmon
