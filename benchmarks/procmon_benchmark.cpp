#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <print>
#include <string>

#include "monitor/process_tree.hpp"
#include "monitor/sampler.hpp"
#include "procfs/stat_parser.hpp"
#include "procmon/formatter.hpp"
#include "procmon/reader.hpp"

namespace {
template <typename Operation>
void Measure(std::string_view name, int iterations, Operation operation) {
  using Clock = std::chrono::steady_clock;
  constexpr std::size_t repetitions{7};
  std::array<double, repetitions> samples{};
  std::size_t checksum{};
  checksum += operation();
  for (auto& sample : samples) {
    const auto start{Clock::now()};
    for (int iteration{}; iteration < iterations; ++iteration) {
      checksum += operation();
    }
    sample = std::chrono::duration<double, std::micro>{Clock::now() - start}.count() / iterations;
  }
  std::ranges::sort(samples);
  std::println(stderr, "{}: {:.3f} us/op median [{:.3f}, {:.3f}], {} x {}, checksum {}", name,
               samples[repetitions / 2], samples.front(), samples.back(), repetitions, iterations,
               checksum);
}
}  // namespace

int main() {
  std::ifstream fixture{"tests/fixtures/procfs/stat"};
  const std::string record{std::istreambuf_iterator<char>{fixture}, {}};
  const auto stat{procfs::reader::ParseProcessStat(record)};
  if (!stat || std::freopen("/dev/null", "w", stdout) == nullptr) {
    return 1;
  }

  const auto previous{procmon::CollectSnapshot()};
  const auto current{procmon::CollectSnapshot()};
  std::println(stderr, "Snapshot sizes: previous {}, current {}", previous.Processes().size(),
               current.Processes().size());
  Measure("Parse fixture", 20'000, [&] {
    const auto parsed{procfs::reader::ParseProcessStat(record)};
    return parsed ? static_cast<std::size_t>(parsed->user_ticks) : 0;
  });
  Measure("Compare snapshots", 2'000, [&] {
    return procmon::CompareSnapshots(previous, current).size();
  });
  Measure("Format one stat", 10'000, [&] {
    return std::format("{}", *stat).size();
  });
  Measure("Construct and print tree", 50, [&] {
    procmon::PrintProcessTree(current);
    std::fflush(stdout);
    return current.Processes().size();
  });
  Measure("Enumerate live PIDs", 50, [] {
    return procfs::reader::GetProcessIDs().size();
  });
  Measure("Collect live snapshot", 25, [] {
    return procmon::CollectSnapshot().Processes().size();
  });
}
