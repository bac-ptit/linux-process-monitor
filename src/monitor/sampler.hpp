#pragma once

#include "procmon/reader.hpp"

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
  /** Whether PID enumeration and stat collection completed without a reported error. */
  procfs::reader::ProcessScanStatus scan_status{procfs::reader::ProcessScanStatus::Unavailable};
  /** First filesystem error reported while enumerating PIDs, if any. */
  std::error_code enumeration_error{};
  /** Number of enumerated PIDs for which no stat record could be collected. */
  std::size_t failed_stat_reads{};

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

/** @brief Classify a PID by its presence and recorded start time in two snapshots. */
enum class ProcessObservation : std::uint8_t {
  OnlyInPrevious,  /**< The PID was recorded only in the previous snapshot. */
  OnlyInCurrent,  /**< The PID was recorded only in the current snapshot. */
  SameIdentity,  /**< Both snapshots record the same PID and start-time ticks. */
  IdentityChanged,  /**< Both snapshots record the PID with different start-time ticks. */
};

/** @brief Pair an observed PID with its classification across two snapshots. */
struct ProcessComparison {
  pid_t pid{};
  ProcessObservation observation{};
};

/**
 * @brief Enumerate PIDs and collect their stat records through Linux procfs.
 * @return A snapshot containing the successfully read and parsed records.
 * @note Uses synchronous procfs I/O, which may block.
 * @warning Scan status describes reported collection failures. Even a
 * complete scan is a sequence of observations rather than an atomic view.
 */
[[nodiscard]] ProcessSnapshot CollectSnapshot();

/**
 * @brief Compare PID observations and recorded start times across two snapshots.
 * @param previous Snapshot to treat as the earlier observation.
 * @param current Snapshot to treat as the later observation.
 * @return Classifications in ascending PID order, one per PID in either snapshot.
 * @note Takes O(n + m) time for snapshots with n and m stored samples.
 * @warning Presence in only one snapshot is an observation. An incomplete
 * scan or failed read can leave a running process absent from either snapshot.
 */
[[nodiscard]] std::vector<ProcessComparison> CompareSnapshots(
    const ProcessSnapshot& previous, const ProcessSnapshot& current);
}  // namespace procmon
