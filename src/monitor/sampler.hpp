#pragma once

#include "procmon/types.hpp"

#include <chrono>
#include <span>
#include <vector>

namespace procmon {
/** @brief Store a procfs process record and its sampling time. */
struct ProcessSample {
  procfs::reader::ProcessStat stat;
  /** Monotonic timestamp taken after the process record was read and parsed. */
  std::chrono::steady_clock::time_point captured_at;
};

/**
 * @brief Own the process samples from one collection pass, ordered by PID.
 * @note Samples are collected sequentially and may describe different instants.
 * @warning Views and pointers borrow the sample storage. Keep it alive while
 * using them and obtain fresh borrows after assignment. Synchronise access
 * if another thread can replace the storage.
 */
struct ProcessSnapshot {
  /** Monotonic timestamp taken before PID enumeration. */
  std::chrono::steady_clock::time_point started_at;
  /** Monotonic timestamp taken after sampling and before sorting. */
  std::chrono::steady_clock::time_point finished_at;
  /**
   * @brief View the stored samples in ascending PID order.
   * @return A read-only span that borrows the snapshot's storage.
   */
  [[nodiscard]] std::span<const ProcessSample> Processes() const;

  /**
   * @brief Find the observed sample for a PID.
   * @param pid PID as recorded by the scanned procfs.
   * @return A pointer that borrows the snapshot's storage.
   * @retval nullptr The PID was not recorded in the snapshot.
   * @note Uses O(log n) comparisons for n stored samples.
   */
  [[nodiscard]] const ProcessSample* Find(pid_t pid) const;

 private:
  friend ProcessSnapshot CollectSnapshot();

  std::vector<ProcessSample> processes_;
};

/**
 * @brief Enumerate PIDs and collect their stat records through Linux procfs.
 * @return A snapshot containing the successfully read and parsed records.
 * @note Uses synchronous procfs I/O, which may block.
 * @warning The result may omit processes if enumeration or stat reads fail.
 */
[[nodiscard]] ProcessSnapshot CollectSnapshot();
}  // namespace procmon
