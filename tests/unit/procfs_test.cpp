#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "procfs/input.hpp"
#include "procfs/stat_parser.hpp"

namespace {
using namespace procfs::reader;

class ProcDirectory : public testing::Test {
 protected:
  void SetUp() override {
    auto pattern{(std::filesystem::temp_directory_path() / "procmon-test-XXXXXX").string()};
    const auto* const created{mkdtemp(pattern.data())};
    ASSERT_NE(created, nullptr);
    directory_ = created;
  }

  void TearDown() override {
    if (!directory_.empty()) {
      std::error_code ignored;
      std::filesystem::remove_all(directory_, ignored);
    }
  }

  std::filesystem::path directory_;
};

TEST_F(ProcDirectory, EnumeratesOnlyPositivePidDirectories) {
  for (const auto* entry : {"17", "204", "self", "0", "-9", "7x", "999999999999999999999"}) {
    ASSERT_TRUE(std::filesystem::create_directory(directory_ / entry));
  }
  std::ofstream{directory_ / "31"} << "numeric regular file";
  const auto scan{detail::ScanProcessIDsAt(directory_)};
  EXPECT_EQ(scan.status, ProcessScanStatus::Complete);
  EXPECT_FALSE(scan.error);
  EXPECT_EQ(scan.pids.size(), 2U);
  EXPECT_NE(std::ranges::find(scan.pids, 17), scan.pids.end());
  EXPECT_NE(std::ranges::find(scan.pids, 204), scan.pids.end());
}

TEST_F(ProcDirectory, DistinguishesAnEmptyDirectoryFromAnOpenFailure) {
  const auto empty{detail::ScanProcessIDsAt(directory_)};
  EXPECT_EQ(empty.status, ProcessScanStatus::Complete);
  EXPECT_TRUE(empty.pids.empty());

  const auto missing{detail::ScanProcessIDsAt(directory_ / "missing")};
  EXPECT_EQ(missing.status, ProcessScanStatus::Unavailable);
  EXPECT_EQ(missing.error, std::errc::no_such_file_or_directory);
  EXPECT_TRUE(missing.pids.empty());
}

TEST_F(ProcDirectory, PreservesResultsWhenAnEntryCannotBeInspected) {
  ASSERT_TRUE(std::filesystem::create_directory(directory_ / "17"));
  std::filesystem::create_symlink("42", directory_ / "42");

  const auto scan{detail::ScanProcessIDsAt(directory_)};
  EXPECT_EQ(scan.status, ProcessScanStatus::Partial);
  EXPECT_EQ(scan.error, std::errc::too_many_symbolic_link_levels);
  EXPECT_EQ(scan.pids, (std::vector<pid_t>{17}));
}

TEST(ProcfsStatus, PreservesInternalWhitespaceAndUsesLastValue) {
  std::istringstream input{
      "Name:\tworker one\nState:\tS (sleeping)\nUid:\t1\t2\t3\t4\n"
      "ignored line\nUid:\t5\t6\t7\t8\n"};
  const auto status{detail::ParseProcessStatus(input)};
  ASSERT_TRUE(status);
  EXPECT_EQ(status->name, "worker one");
  EXPECT_EQ(status->state, "S (sleeping)");
  EXPECT_EQ(status->metadata.at("Uid"), "5\t6\t7\t8");
}

TEST(ProcfsStatus, RejectsMissingStateAndStreamFailure) {
  std::istringstream empty{};
  std::istringstream no_state{"Name: example\n"};
  std::istringstream io_failure{"State: R\n"};
  io_failure.setstate(std::ios::badbit);
  EXPECT_FALSE(detail::ParseProcessStatus(empty));
  EXPECT_FALSE(detail::ParseProcessStatus(no_state));
  EXPECT_FALSE(detail::ParseProcessStatus(io_failure));
}

TEST(ProcfsCmdline, PreservesEmptyArgumentsAndAnEmptyResult) {
  using namespace std::string_literals;
  std::istringstream input{"prog\0\0two words\0"s};
  std::istringstream empty{};
  std::istringstream failed{};
  failed.setstate(std::ios::badbit);
  const auto args{detail::ParseCommandLine(input)};
  ASSERT_TRUE(args);
  EXPECT_EQ(*args, (std::vector<std::string>{"prog", "", "two words"}));
  const auto no_args{detail::ParseCommandLine(empty)};
  ASSERT_TRUE(no_args);
  EXPECT_TRUE(no_args->empty());
  EXPECT_FALSE(detail::ParseCommandLine(failed));
  EXPECT_FALSE(GetProcessExecutable(-1));
}

std::string StatRecord(std::string_view user_ticks) {
  std::string result{"42 (name )\nwith spaces) R 1 2 3 0 -1 7 0 0 0 0 "};
  result.append(user_ticks);
  result.append(" 2 0 0 20 0 1 0 500 4096 1");
  for (int field{25}; field < 52; ++field) {
    result.append(" 0");
  }
  return result + " 0\n";
}

TEST(ProcfsStat, ParsesValidDataAndRejectsOverflowAndTruncation) {
  const auto record{ParseProcessStat(StatRecord("18446744073709551615"))};
  ASSERT_TRUE(record);
  EXPECT_EQ(record->comm, "name )\nwith spaces");
  EXPECT_EQ(record->user_ticks, UINT64_MAX);
  EXPECT_EQ(record->resident_memory_pages, 1);
  EXPECT_FALSE(ParseProcessStat(StatRecord("18446744073709551616")));
  EXPECT_FALSE(ParseProcessStat(""));
  EXPECT_FALSE(ParseProcessStat("42 (worker) R 1 2\n"));
}

TEST(ProcfsStat, RejectsNegativeUnsignedCpuCounter) {
  EXPECT_FALSE(ParseProcessStat(StatRecord("-1")));
}

TEST(ProcfsStat, RejectsAdjacentStateAndPidTokens) {
  auto record{StatRecord("123")};
  record.replace(record.find(" R 1 "), 5, " R1 ");
  EXPECT_FALSE(ParseProcessStat(record));
}

TEST(ProcfsStat, RejectsAdjacentSignedFields) {
  auto record{StatRecord("123")};
  record.replace(record.find(" R 1 2 "), 7, " R 1+2 ");
  EXPECT_FALSE(ParseProcessStat(record));
}

TEST(ProcfsStat, RejectsInvalidStateAndMissingNameSeparators) {
  for (const auto* prefix : {"42 (worker) Q ", "42(worker) R ", "42 (worker)R "}) {
    auto record{StatRecord("123")};
    record.replace(0, record.find(" R ") + 3, prefix);
    EXPECT_FALSE(ParseProcessStat(record)) << prefix;
  }
}

TEST(ProcfsStat, RejectsTrailingNumericCharactersAndSignedOverflow) {
  EXPECT_FALSE(ParseProcessStat(StatRecord("123abc")));
  auto record{StatRecord("123")};
  record.replace(record.find(" R 1 "), 5, " R 999999999999999999999 ");
  EXPECT_FALSE(ParseProcessStat(record));

  auto extra{StatRecord("123")};
  extra.insert(extra.size() - 1, " 0");
  EXPECT_FALSE(ParseProcessStat(extra));
}
}  // namespace
