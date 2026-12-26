#pragma once

#include "monitor/sampler.hpp"

namespace procmon {
/**
 * @brief Print the observed parent-child relationships to standard output.
 * @param snapshot Process samples with their recorded parent PIDs.
 * @note Siblings appear in PID order. Samples without an observed parent
 * appear at the top level.
 */
void PrintProcessTree(const ProcessSnapshot& snapshot);
}  // namespace procmon
