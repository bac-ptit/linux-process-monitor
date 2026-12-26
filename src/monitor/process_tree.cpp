#include "monitor/process_tree.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <print>
#include <span>
#include <stack>
#include <string>
#include <string_view>
#include <vector>

namespace procmon {
namespace {
struct ProcessAdjacencyList {
  std::vector<std::vector<std::size_t>> children;
  std::vector<std::size_t> roots;
};

ProcessAdjacencyList BuildAdjacencyList(const ProcessSnapshot& snapshot);
void PrintSubtree(std::span<const ProcessSample> samples,
                  const ProcessAdjacencyList& adjacency,
                  std::vector<bool>& printed, std::size_t root);
}  // namespace

void PrintProcessTree(const ProcessSnapshot& snapshot) {
  const auto samples{snapshot.Processes()};
  const auto adjacency{BuildAdjacencyList(snapshot)};
  std::vector<bool> printed(samples.size());

  for (const auto root : adjacency.roots) {
    PrintSubtree(samples, adjacency, printed, root);
  }
  // A cycle from inconsistent procfs observations has no natural root.
  for (std::size_t index{}; index < samples.size(); ++index) {
    if (!printed[index]) {
      PrintSubtree(samples, adjacency, printed, index);
    }
  }
}

namespace {
struct TreeFrame {
  std::size_t parent;
  std::size_t next_child{};
  std::size_t prefix_size;
};

struct TreeChild {
  std::size_t index;
  bool is_last;
};

/** @brief Print a process label on one line, replacing ASCII control bytes. */
void PrintProcess(const ProcessSample& sample, std::string_view prefix,
                  std::string_view connector) {
  const auto& name{sample.stat.comm};
  const auto is_control{[](const unsigned char byte) {
    return byte < 0x20 || byte == 0x7f;
  },};
  std::string sanitised_name{};
  std::string_view label{name};
  if (std::ranges::any_of(name, is_control)) {
    sanitised_name = name;
    std::ranges::replace_if(sanitised_name, is_control, '?');
    label = sanitised_name;
  }
  std::println("{}{}{} ({})", prefix, connector, label, sample.stat.pid);
}

/** @brief Link each sample to its observed parent by index, or mark it as a root. */
ProcessAdjacencyList BuildAdjacencyList(const ProcessSnapshot& snapshot) {
  const auto samples{snapshot.Processes()};
  ProcessAdjacencyList adjacency{};
  adjacency.children.resize(samples.size());
  for (std::size_t index{}; index < samples.size(); ++index) {
    if (const auto* parent{snapshot.Find(samples[index].stat.ppid)};
        (parent != nullptr) && parent != &samples[index]) {
      const auto parent_index{static_cast<std::size_t>(std::distance(samples.data(), parent))};
      adjacency.children[parent_index].push_back(index);
    } else {
      adjacency.roots.push_back(index);
    }
  }
  return adjacency;
}

/**
 * @brief Advance the frame to its next unprinted child.
 * @return The child index and whether it is the last unprinted sibling.
 * @retval std::nullopt All children have already been processed.
 */
std::optional<TreeChild> NextChild(TreeFrame& frame,
                                  const ProcessAdjacencyList& adjacency,
                                  const std::vector<bool>& printed) {
  const auto& siblings{adjacency.children[frame.parent]};
  while (frame.next_child < siblings.size() && printed[siblings[frame.next_child]]) {
    ++frame.next_child;
  }
  if (frame.next_child == siblings.size()) {
    return std::nullopt;
  }

  const auto index{siblings[frame.next_child++]};
  return TreeChild{
      .index = index,
      .is_last = std::ranges::all_of(
          std::span{siblings}.subspan(frame.next_child),
          [&printed](std::size_t sibling) -> bool { return printed[sibling]; }),
  };
}

/** @brief Print one branch in depth-first order without revisiting samples. */
void PrintSubtree(const std::span<const ProcessSample> samples,
                  const ProcessAdjacencyList& adjacency,
                  std::vector<bool>& printed,
                  const std::size_t root) {
  PrintProcess(samples[root], "", "");
  printed[root] = true;
  if (adjacency.children[root].empty()) {
    return;
  }

  std::stack<TreeFrame, std::vector<TreeFrame>> stack{};
  std::string prefix{};
  stack.push({
      .parent = root,
      .prefix_size = 0,
  });

  while (!stack.empty()) {
    auto& frame{stack.top()};
    const auto child{NextChild(frame, adjacency, printed)};
    if (!child) {
      stack.pop();
      continue;
    }

    prefix.resize(frame.prefix_size);
    PrintProcess(samples[child->index], prefix, child->is_last ? "└── " : "├── ");
    printed[child->index] = true;

    // Extend the vertical guide only when another sibling follows.
    prefix += child->is_last ? "    " : "│   ";
    stack.push({
        .parent = child->index,
        .prefix_size = prefix.size(),
    });
  }
}
}  // namespace
}  // namespace procmon
