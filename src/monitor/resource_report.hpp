#pragma once

#include <chrono>

namespace procmon {
/**
 * @brief Print one resource report based on two snapshots.
 * @note Waits 100 ms between the two scans to collect CPU measurements.
 */
void PrintResourcesOnce();

/**
 * @brief Print resource reports until the user presses q or input ends.
 * @param interval Target time between the start of consecutive scans.
 * @note Lifecycle messages report differences in observations. Incomplete
 * scans are flagged. The watch checks input between synchronous reports.
 * @retval 0 The watch ended normally.
 * @retval 1 The interval is outside [1, INT_MAX] milliseconds, or initialising
 * input, reading input or flushing output failed.
 */
[[nodiscard]] int WatchResources(std::chrono::milliseconds interval);
}  // namespace procmon
