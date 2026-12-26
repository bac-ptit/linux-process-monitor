#pragma once

#include "monitor/sampler.hpp"

namespace procmon {
/**
 * @brief Estimate CPU utilisation from two samples of a process.
 * @param previous Earlier sample with cumulative user and system clock ticks.
 * @param current Later sample with cumulative user and system clock ticks.
 * @return CPU utilisation as a percentage of one logical CPU. A process using
 * multiple CPUs can exceed 100 per cent.
 * @retval std::nullopt The PIDs or recorded start times differ, the elapsed
 * time is non-positive, either counter decreased, or `sysconf(_SC_CLK_TCK)`
 * returned a non-positive tick rate.
 * @note Uses elapsed monotonic time and the system clock tick rate.
 */
[[nodiscard]] std::optional<double> CalculateCpuPercent(
    const ProcessSample& previous, const ProcessSample& current);

/**
 * @brief Convert a process's virtual address space size from bytes to GiB.
 * @param stat Process record containing the virtual memory size in bytes.
 * @return Virtual address space size in GiB (1 GiB = 2^30 bytes).
 */
[[nodiscard]] double VirtualMemoryGiB(const procfs::reader::ProcessStat& stat);

/**
 * @brief Convert Linux's resident set estimate from pages to MiB.
 * @param stat Process record containing the resident set size in pages.
 * @return Resident set estimate in MiB (1 MiB = 2^20 bytes).
 * @retval std::nullopt The resident page count is negative or
 * `sysconf(_SC_PAGESIZE)` returned a non-positive page size.
 */
[[nodiscard]] std::optional<double> ResidentMemoryMiB(
    const procfs::reader::ProcessStat& stat);
}  // namespace procmon
