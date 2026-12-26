#include "metrics/process_metrics.hpp"

#include <unistd.h>

namespace procmon {
namespace {
constexpr double kBytesPerMiB{1024.0 * 1024.0};
constexpr double kBytesPerGiB{kBytesPerMiB * 1024.0};
}  // namespace

std::optional<double> CalculateCpuPercent(const ProcessSample& previous,
                                          const ProcessSample& current) {
  const auto& first{previous.stat};
  const auto& second{current.stat};
  const std::chrono::duration<double> elapsed{current.captured_at - previous.captured_at};
  const auto ticks_per_second{sysconf(_SC_CLK_TCK)};
  if (first.pid != second.pid || first.start_time_ticks != second.start_time_ticks ||
      ticks_per_second <= 0 || elapsed.count() <= 0.0 ||
      second.user_ticks < first.user_ticks || second.system_ticks < first.system_ticks) {
    return std::nullopt;
  }

  const auto delta_ticks{static_cast<double>(second.user_ticks - first.user_ticks) +
                         static_cast<double>(second.system_ticks - first.system_ticks)};
  return 100.0 * delta_ticks /
         (static_cast<double>(ticks_per_second) * elapsed.count());
}

double VirtualMemoryGiB(const procfs::reader::ProcessStat& stat) {
  return static_cast<double>(stat.virtual_memory_bytes) / kBytesPerGiB;
}

std::optional<double> ResidentMemoryMiB(const procfs::reader::ProcessStat& stat) {
  const auto page_size{sysconf(_SC_PAGESIZE)};
  if (page_size <= 0 || stat.resident_memory_pages < 0) {
    return std::nullopt;
  }
  return static_cast<double>(stat.resident_memory_pages) *
         static_cast<double>(page_size) / kBytesPerMiB;
}
}  // namespace procmon
