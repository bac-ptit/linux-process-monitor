# SCRUM-36 validation gap audit

**Parser fix follow-up:** The two blocking regressions below now pass after
the approved change to space-delimited tokens and full-token conversion with
`std::from_chars`. The ordinary, sanitised and Clang coverage suites each
passed 26/26. The Linux audit also passed. The original findings and counts
below are retained as the pre-fix audit record; the other coverage gaps still
apply.

## Acceptance decision

**Do not mark SCRUM-36 complete.** Two new regression tests reproduced a stat
parser defect under GCC, GCC with ASan/UBSan/LSan, and Clang with LLVM coverage.
The parser accepts `R1` as two fields and `1+2` as two adjacent signed fields.
The stream extractions in [ParseStatFields](../src/procfs/stat_parser.cpp)
allow a token boundary to be inferred without a whitespace delimiter.
Malformed records can therefore be accepted as process metadata.

All three audit CTest executions returned **22/24 passed**, with the same two
failures and no skipped tests. They are retained as ordinary failing tests.
No production code was changed. The proposed fix is to read each required
state or numeric field as a complete whitespace-delimited token and validate
it before assigning it. This needs explicit approval. Keep the current test
cases and rerun the suite after any fix.

## Functional and robustness matrix

The statuses reflect observed evidence or explicitly identified gaps.
`PARTIALLY TESTED` means at least one relevant case was exercised but a
material variant remains. ‘Blocking’ is relative to the original SCRUM-36
requirements and the acceptance decision above.

| Original requirement or requested scenario | Method and evidence | Status | Limitation and priority |
| --- | --- | --- | --- |
| Positive numeric PIDs, non-numeric names, invalid PIDs, numeric files | `ProcDirectory.EnumeratesOnlyPositivePidDirectories` | PASS | Synthetic directory, plus real enumeration in the reader smoke test. |
| Empty enumeration and inaccessible directory | `ProcDirectory.DistinguishesAnEmptyDirectoryFromAnOpenFailure`; audit injected `getdents64` EIO on the first call and verified the unavailable diagnostic. | PASS | Covers these semantics, not every possible mount restriction. |
| Directory inspection and iteration failures | `ProcDirectory.PreservesResultsWhenAnEntryCannotBeInspected` tests an ELOOP entry; `strace` injection on the second `getdents64` verified a partial enumeration diagnostic after the first successful read. | PASS | One controlled mid-scan EIO path. |
| Valid, empty and truncated stat; missing required and optional fields | `ProcfsStat.ParsesValidDataAndRejectsOverflowAndTruncation` and `procfs_stat_parser_test`; historical layouts without exit status are accepted. | PASS | Supported layouts only. |
| Names with spaces, parentheses, newline and unusual bytes | Stat fixtures preserve spaces, parentheses and newline; tree tests compare exact hierarchy output. Fuzzing includes arbitrary bytes. | PARTIALLY TESTED | No exact-output oracle for every encoding or control character. Non-blocking. |
| Unsigned negatives, overflow and malformed numeric fields | `ProcfsStat.RejectsNegativeUnsignedCpuCounter`, overflow regression and stat unit fixtures. | PASS | Signed field boundaries are assessed separately below. |
| Partially numeric and malformed token boundaries | `ProcfsStat.RejectsAdjacentStateAndPidTokens` and `ProcfsStat.RejectsAdjacentSignedFields` fail in GCC, sanitised GCC and Clang. | FAIL | **Blocking.** Do not mark complete based on coverage or crash-free fuzzing. |
| Status parser and NUL-separated or empty arguments | `ProcfsStatus.*` tests whitespace, repeated fields, missing state and stream error; `ProcfsCmdline.PreservesEmptyArgumentsAndAnEmptyResult` checks NULs, empty args and bad streams. | PASS | This validates current stream contracts; no exhaustive malformed status grammar. |
| Ordinary exec, live process creation and termination | `procmon_watch_smoke` observes appearance and disappearance; audit compares fork/exec name and PPID to `ps`, then checks disappearance after reap. | PASS | An exec that replaces an image between two samples of the same live process was not separately tested. |
| Zombie processes | Audit uses `waitid(WNOWAIT)` before reaping, and matches the monitor's exact Z state against `ps`. | PASS | One stable child zombie. |
| Missing process, unavailable executable, permission failure | `procfs_smoke` tests a missing PID; `LinuxProcfs.HandlesPermissionDenialAndExitAfterEnumeration` verifies a non-dumpable child's denied exe link. | PASS | No global procfs access settings changed. |
| Process disappears during collection | `LinuxProcfs.HandlesPermissionDenialAndExitAfterEnumeration` deterministically enumerates before killing/reaping and reading; short-lived churn also overlapped live scans. | PARTIALLY TESTED | A specific exit while the directory iterator is advancing was not forced. Non-blocking. |
| Reparenting | `procmon_linux_smoke` validates a genuine parent change in tree output using a test-scoped subreaper. | PASS | One controlled ancestry change. |
| CPU ticks, elapsed time, counter regression, >100%, memory and large inputs | `Metrics.UsesActualElapsedTimeAndAllowsMoreThanOneCpu`, `RejectsInvalidTimeCounterRegressionAndNewIdentities`, and `ConvertsBytesAndPagesWithoutAnIntegerProduct`. | PARTIALLY TESTED | Host `sysconf()` failure and extreme synthetic clock endpoint subtraction are untested. Non-blocking. |
| Snapshot ordering, comparison and identity changes | `SnapshotComparison.OrdersSamplesAndReportsAllIdentityChanges` and synthetic missing/unavailable snapshots cover ordered lookup and the four comparison outcomes. | PARTIALLY TESTED | No controlled real kernel PID reuse or test of duplicate records. No attempt to force PID reuse through host settings. Non-blocking for the observation model. |
| Tree roots, nesting, missing parents, self-parent, cycles and depth | `ProcessTree.RendersSortedNestedRootsAndOrphansExactly` and `TerminatesOnCyclesAndDeepHierarchies`, including 512 levels. | PASS | Exact expected output for the fixtures. |
| Scheduling, snapshot reuse, invalid interval, stopping | `PollingLoop.ReusesThePreviousSnapshotAndSchedulesFromScanStart`, `ReturnsInputAndOutputErrorsWithoutFurtherCollection`, and `procmon_watch_smoke`. | PARTIALLY TESTED | Controlled deadlines and a bounded live watch do not establish worst-case latency or no busy loop under every I/O configuration. Non-blocking. |
| Incomplete snapshot, terminal input/output failure and cleanup | Synthetic snapshot failures, injected first/second `getdents64` EIO, first `poll` EIO, `/dev/full` output, and `q`/SIGINT/SIGTERM pseudo-terminal checks. The fault cases verify terminal restoration. | PARTIALLY TESTED | Terminal setup failure and terminal restore syscall failure have no controlled tests. Non-blocking. |
| Repeated collection and resource cleanup | The bounded churn run produced 100 reports, with 40 RSS and descriptor observations. Memcheck on the reader reported zero bytes in use at exit. | PARTIALLY TESTED | An eight-second run and a smoke process cannot establish long-term stability. Non-blocking. |

## Tool execution matrix

Versions below are from the same project environment as the recorded runs.
Earlier evidence is retained where the audit did not need to rerun the tool.

| Tool or original analysis phase | Status | Execution evidence | Limitation and priority |
| --- | --- | --- | --- |
| GoogleTest 1.18.0 and CTest 4.5.1 | FAIL | `pixi run -e validation test`: 22/24 in `build/scrum36-audit-ctest.log`. | **Blocking parser assertions.** |
| AddressSanitizer, UndefinedBehaviourSanitizer and integrated LeakSanitizer | PASS | `test-sanitizers`, GCC 15.3.0, `-fsanitize=address,undefined`, leak detection enabled. Current log records the same two assertion failures, with no sanitiser diagnostics. | Tool execution passed as an analysis check; the suite exited non-zero. |
| Valgrind Memcheck 3.28.1 | PASS | `test-valgrind`: zero errors and zero bytes in use at exit in `build/scrum36-test-valgrind.log`. | Reader smoke only. Non-blocking. |
| Clang-Tidy 23.1.7 | PASS | `static-analysis`: nine retained warnings in `build/validation/clang-tidy.txt`. | Includes a catch-handler diagnostic and style warnings. PASS means executed, not warning-free. |
| Clang Static Analyser 23.1.7 | PASS | Same invocation used configured `clang-analyzer-*` checks on production source files. No analyser diagnostic was reported. | No separate analyser driver run. Non-blocking. |
| LLVM coverage 23.1.8 | PASS | Audit `coverage`: **89.67% line, 97.83% function, 75.99% branch** under `src/`. Report emitted despite the two test failures. | Neither full branch coverage nor a correctness result. |
| libFuzzer 23.1.8 | PASS | `fuzz`: five seeds, 733,480 executions, 11 s, 429 final corpus entries; no crash or sanitiser finding in `build/scrum36-fuzz.log`. | The harness checks crashes and sanitiser errors, not whether the parser rejects every invalid input. |
| Google Benchmark | NOT APPLICABLE | Not executed. The roadmap allows an alternative; the existing Release `benchmark` used seven batches and reports medians and min–max. | The alternative ran. No dependency needed. |
| perf 7.3.11 | PARTIALLY TESTED | `profile` recorded counting events; `profile-record` produced 43 flat software samples and ran `perf report`. | Hardware sampling and call stacks were **BLOCKED BY ENVIRONMENT**. No privileged retry. Non-blocking. |
| strace 7.4 | PASS | `trace` recorded syscall counts. `audit-linux` verified injected directory and polling failures. | Tracing perturbs timings. |
| heaptrack | BLOCKED BY ENVIRONMENT | Absent from PATH; never executed. `profile-heap` successfully ran Valgrind Massif and `ms_print`. | Heap profiling was completed with an alternative. |
| ThreadSanitizer | NOT APPLICABLE | Not executed. Production uses a single polling thread of execution and POSIX signal handlers; the test workers are separate processes. | Reassess if application threads are introduced. |

## Additional engineering checks

| Additional recommendation | Status | Evidence and remaining limitation |
| --- | --- | --- |
| Differential testing | PARTIALLY TESTED | `audit-linux` compared PPID, executed image name and zombie state against procps-ng `ps` 4.0.6. It did not compare CPU percentages or RSS across tools with differing sample times. Non-blocking. |
| Rapid child creation and termination | PASS | The bounded local watch ran under more than a thousand short-lived child executions. It checks progress and cleanup, not that each child appears in output. |
| Fault injection | PASS | `strace` injected EIO into initial/mid-directory reads and polling. `/dev/full` checked the output failure path. |
| RSS and descriptor soak | PARTIALLY TESTED | Eight seconds at an 80 ms interval, 100 reports and 40 samples. Open descriptors ranged from three to four. No multi-minute or multi-hour leak trend was measured. Non-blocking. |
| Debug and Release builds | PASS | Verified GCC Debug build and existing Release benchmark build. The audited tests exposed the same functional regression across Debug toolchains. |
| GCC and Clang compatibility | PASS | GCC 15.3.0 built Debug and Release; Clang 23.1.8 built Debug coverage and the optimised fuzz target. No full Clang Release CLI validation. Non-blocking. |
| Heap allocation profiling | PARTIALLY TESTED | Massif recorded 162,328 bytes peak heap including overhead for one tree run; Memcheck measured allocations for one reader smoke run. No allocation counts per refresh. Non-blocking. |
| Benchmark reproducibility | PARTIALLY TESTED | The benchmark preset, bounded profiler tasks, repetitions and conditions are documented. No repeated independent host or load comparison. Non-blocking. |

## Reproduction and next steps

Use the existing Pixi environment from the repository root:

```bash
pixi run -e validation audit-linux
pixi run -e validation test
pixi run -e validation test-sanitizers
pixi run -e validation coverage
```

The Linux audit requires Python, `ps`, `strace`, pseudo-terminals and
`/dev/full`. No package was installed or host security setting changed.
The three test tasks currently report the two parser failures. Nothing should
be marked complete until those regressions pass after an approved production
fix. Keep the remaining environment-dependent and extended soak work visible.
