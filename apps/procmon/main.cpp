#include <charconv>
#include <chrono>
#include <cstdio>
#include <exception>
#include <optional>
#include <print>
#include <string_view>

#include "monitor/process_tree.hpp"
#include "monitor/resource_report.hpp"
#include "monitor/sampler.hpp"

namespace {
using namespace std::chrono_literals;

/** @brief Parse a positive polling interval in milliseconds. */
std::optional<std::chrono::milliseconds> ParseInterval(std::string_view text) {
  int milliseconds{};
  const auto* end{text.data() + text.size()};
  const auto [ptr, error]{std::from_chars(text.data(), end, milliseconds)};
  if (error != std::errc{} || ptr != end || milliseconds <= 0) {
    return std::nullopt;
  }
  return std::chrono::milliseconds{milliseconds};
}
}  // namespace

/**
 * @brief Show resource usage, watch for refreshed metrics or print a process tree.
 */
int main(int argc, char* argv[]) try {
  if (argc == 2 && std::string_view{argv[1]} == "--tree") {
    procmon::PrintProcessTree(procmon::CollectSnapshot());
    return 0;
  }
  if ((argc == 2 || argc == 3) && std::string_view{argv[1]} == "--watch") {
    const auto interval{argc == 3 ? ParseInterval(argv[2]) : std::optional{1000ms}};
    if (!interval) {
      std::println(stderr, "The polling interval must be a positive integer in milliseconds.");
      return 1;
    }
    return procmon::WatchResources(*interval);
  }
  if (argc != 1) {
    std::println(stderr, "Usage: procmon [--tree | --watch [interval-ms]]");
    return 1;
  }

  procmon::PrintResourcesOnce();
} catch (const std::exception& error) {
  std::println(stderr, "procmon: {}", error.what());
  return 1;
}
