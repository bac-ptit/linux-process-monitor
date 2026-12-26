#include "monitor/polling_loop.hpp"

#include <utility>

namespace procmon::detail {
PollingResult RunPollingLoop(std::chrono::milliseconds interval,
                             const PollingOperations& operations) {
  ProcessSnapshot previous{};
  while (!operations.stopping()) {
    auto current{operations.collect()};
    if (!operations.report(previous, current)) {
      return PollingResult::OutputError;
    }

    const auto deadline{current.started_at + interval};
    previous = std::move(current);

    switch (operations.wait(deadline)) {
      case RefreshAction::Refresh:
        break;
      case RefreshAction::Quit:
        return PollingResult::Stopped;
      case RefreshAction::InputError:
        return PollingResult::InputError;
    }
  }
  return PollingResult::Stopped;
}
}  // namespace procmon::detail
