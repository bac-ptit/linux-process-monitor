#pragma once

#include <chrono>
#include <functional>

#include "monitor/sampler.hpp"

namespace procmon::detail {
enum class RefreshAction { Refresh, Quit, InputError };
enum class PollingResult { Stopped, InputError, OutputError };

/** @brief Provide the collection, reporting and input operations for a watch. */
struct PollingOperations {
  std::function<ProcessSnapshot()> collect;
  std::function<bool(const ProcessSnapshot&, const ProcessSnapshot&)> report;
  std::function<RefreshAction(std::chrono::steady_clock::time_point)> wait;
  std::function<bool()> stopping;
};

/**
 * @brief Pass consecutive snapshots to the reporter until the watch stops.
 * @param interval Positive target interval between scan starts.
 * @param operations Callbacks for collecting, reporting, waiting and stopping.
 * @note The first previous snapshot is unavailable. Deadlines derive from the
 * current scan's start time, including when reporting takes longer than a scan.
 */
[[nodiscard]] PollingResult RunPollingLoop(std::chrono::milliseconds interval,
                                           const PollingOperations& operations);
}  // namespace procmon::detail
