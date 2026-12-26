"""Run validation commands that require multiple tools or a bounded workload."""

import os
from pathlib import Path
import subprocess
import sys
import time


def run(args, **kwargs):
    return subprocess.run(args, check=False, **kwargs).returncode


def coverage():
    build = Path("build/coverage")
    raw = build / "profiles"
    raw.mkdir(exist_ok=True)
    for report in raw.glob("*.profraw"):
        report.unlink()
    env = {**os.environ, "LLVM_PROFILE_FILE": str((raw / "%p-%m.profraw").resolve())}
    result = run(["ctest", "--test-dir", str(build), "--output-on-failure"], env=env)
    profiles = sorted(raw.glob("*.profraw"))
    if not profiles:
        print("No LLVM profiles produced.", file=sys.stderr)
        return 1
    merged = build / "coverage.profdata"
    merge = run(["llvm-profdata", "merge", "-sparse", "-o", str(merged), *map(str, profiles)])
    if merge:
        return merge
    objects = [build / name for name in (
        "procmon", "procfs_smoke", "procfs_stat_parser_test", "procfs_unit", "monitor_unit")]
    command = ["llvm-cov", "report", str(objects[0]), "-instr-profile", str(merged)]
    for binary in objects[1:]:
        command.extend(["-object", str(binary)])
    command.extend(["-show-branch-summary", *map(str, sorted(Path("src").rglob("*.cpp")))])
    with (build / "coverage.txt").open("w") as output:
        report = run(command, stdout=output)
    print((build / "coverage.txt").read_text(), end="")
    return result or report


def static_analysis():
    source = [str(path) for root in ("apps", "src") for path in sorted(Path(root).rglob("*.cpp"))]
    with Path("build/validation/clang-tidy.txt").open("w") as log:
        result = run(["clang-tidy", "-p", "build/validation", *source], stdout=log,
                     stderr=subprocess.STDOUT)
    print("Clang-Tidy and Clang Static Analyzer log: build/validation/clang-tidy.txt")
    return result


def watch_with(tool):
    build = Path("build/benchmark")
    binary = str(build / "procmon")
    if tool == "profile":
        command = ["perf", "stat", "-e",
                   "task-clock,cycles,instructions,cache-misses,branch-misses,context-switches,page-faults"]
    elif tool == "profile-record":
        command = ["perf", "record", "-e", "cpu-clock:u", "-F", "999",
                   "-o", str(build / "perf.data"), "--"]
    elif tool == "profile-memory":
        command = ["/usr/bin/time", "-v"]
    else:
        command = ["strace", "-c", "-f", "-o", str(build / "strace-summary.txt")]
    with subprocess.Popen([*command, binary, "--watch", "100"], stdin=subprocess.PIPE,
                          stdout=subprocess.DEVNULL) as process:
        try:
            time.sleep(1)
            if process.poll() is None:
                try:
                    process.stdin.write(b"q")
                    process.stdin.flush()
                except BrokenPipeError:
                    pass
            result = process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            raise
    if result:
        return result
    if tool == "profile-record":
        return run(["perf", "report", "--stdio", "--percent-limit", "2", "-i",
                    str(build / "perf.data")])
    if tool == "trace":
        print((build / "strace-summary.txt").read_text(), end="")
    return 0


def heap_profile():
    build = Path("build/benchmark")
    output = build / "massif.out"
    result = run(["valgrind", "--tool=massif", f"--massif-out-file={output}",
                  str(build / "procmon"), "--tree"], stdout=subprocess.DEVNULL)
    if result:
        return result
    with (build / "massif-summary.txt").open("w") as summary:
        return run(["ms_print", str(output)], stdout=summary)


if __name__ == "__main__":
    action = sys.argv[1]
    if action == "coverage":
        sys.exit(coverage())
    if action == "static":
        sys.exit(static_analysis())
    if action in {"profile", "profile-record", "profile-memory", "trace"}:
        sys.exit(watch_with(action))
    if action == "profile-heap":
        sys.exit(heap_profile())
    raise SystemExit(f"Unknown validation action: {action}")
