#include <gtest/gtest.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <format>

#include "procmon/reader.hpp"

namespace {
TEST(LinuxProcfs, HandlesPermissionDenialAndExitAfterEnumeration) {
  using namespace procfs::reader;
  const auto child{fork()};
  ASSERT_GE(child, 0);
  if (child == 0) {
    if (prctl(PR_SET_DUMPABLE, 0L, 0L, 0L, 0L) != 0) {
      _exit(77);
    }
    raise(SIGSTOP);
    _exit(0);
  }

  int status{};
  const auto stopped{waitpid(child, &status, WUNTRACED)};
  if (stopped == child && WIFEXITED(status) && WEXITSTATUS(status) == 77) {
    GTEST_SKIP() << "PR_SET_DUMPABLE is unavailable to the child";
  }

  const auto pids{GetProcessIDs()};
  const auto stat{GetProcessStat(child)};
  std::error_code error{};
  static_cast<void>(std::filesystem::read_symlink(std::format("/proc/{}/exe", child), error));
  const auto executable{GetProcessExecutable(child)};
  if (stopped != child || WIFSTOPPED(status)) {
    kill(child, SIGKILL);
    EXPECT_EQ(waitpid(child, &status, 0), child);
  }

  ASSERT_EQ(stopped, child);
  EXPECT_NE(std::ranges::find(pids, child), pids.end());
  ASSERT_TRUE(stat);
  EXPECT_EQ(stat->pid, child);
  EXPECT_FALSE(GetProcessStat(child));

  if (!error) {
    GTEST_SKIP() << "This environment can read a non-dumpable child's executable link";
  }
  EXPECT_EQ(error, std::errc::permission_denied);
  EXPECT_FALSE(executable);
}
}  // namespace
