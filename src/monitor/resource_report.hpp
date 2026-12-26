#pragma once

namespace procmon {
/**
 * @brief Print one resource report based on two snapshots.
 * @note Waits 100 ms between the two scans to collect CPU measurements.
 */
void PrintResourcesOnce();
}  // namespace procmon
