# SCRUM-36 engineering validation report

The [validation gap audit](scrum-36-validation-audit.md) supersedes this
report's acceptance assessment. It adds two failing parser regression tests.
The measurements and successful runs below describe the earlier validation pass.

## Executive summary and assessment

The baseline Debug build passed its three existing CTest entries. After the
approved testability refactor and parser fix, the expanded validation suite
passed **22/22** tests, including **18 unit** and **four Linux integration**
entries. The ASan, UBSan and leak detection run also passed all 22. The Release
build and benchmark completed. These results establish a reproducible baseline
for the current implementation and the tested Linux environment.

The parser regression was real: a malformed `utime` value of `-1` was accepted
as an unsigned integer. The regression test failed before the fix. The
approved fix now requires complete decimal tokens for unsigned stat fields
and rejects negative values, trailing characters and overflow. No performance
optimisation was applied. This report does not assert Jira status.

## Strategy and interfaces

- **Deterministic tests:** Use a temporary directory to supply PID names, a
  self-referencing symlink to force an entry inspection error, and in-memory
  streams or text to supply metadata. The real procfs paths remain the defaults.
- **Metrics, snapshots and tree:** Use fixed clock samples and a test-linked
  reader to control process records and failures. The tree tests compare exact
  output, including missing parents, a self-parent, a cycle and a 512-level
  hierarchy. Tick and page conversions use the host's reported constants.
- **Polling:** Inject collection, reporting, waiting and stopping operations
  into the polling loop. Verify the exact requested deadline and previous
  snapshot without sleeping. The live CLI tests separately cover the terminal.
- **Linux integration:** Start and reap controlled child processes. Observe
  appearance and disappearance through the watch. Verify reparenting with a
  subreaper scoped to the test process, a PID disappearing after enumeration,
  executable-link permission denial for a non-dumpable child, and terminal
  restoration after `q`, SIGINT and SIGTERM. The permission test can skip on a
  host where the read is permitted. It passed without skipping on this host.
  [Linux process dumpability](https://man7.org/linux/man-pages/man2/PR_SET_DUMPABLE.2const.html)

PID and start-time comparisons are observations from sequential scans. A
process may become unreadable, change parent or start and exit entirely between
scans. Absence from a snapshot is insufficient evidence of a process exit.

## Tools and build results

| Tool | Version used |
| --- | --- |
| Pixi, CMake/CTest, Ninja | 0.87.0, 4.5.1, 1.13.2 |
| GCC and GoogleTest | 15.3.0, 1.18.0 |
| Clang, libFuzzer toolchain, llvm-cov, llvm-profdata | 23.1.8 |
| Clang-Tidy and its Clang Static Analyzer checks | 23.1.7 |
| Python | 3.15.3 |
| perf, strace, Valgrind | 7.3.11, 7.4, 3.28.1 |

The Debug, GoogleTest, instrumented and Release targets built successfully.
GoogleTest lives in the separate Pixi `validation` environment. The LLVM
coverage and fuzz builds use the matching Clang compiler, tools and runtimes
available on the host through `PATH`. The Linux smoke tests use Python's
standard library and a pseudo-terminal. The profiling tasks use the system
`perf`, `strace`, `/usr/bin/time`, Valgrind and `ms_print`. No system package
was installed and no kernel or host security setting was changed.

No TSan run was needed because the application does not start worker threads.
Cppcheck and heaptrack were unavailable. Clang-Tidy and the Clang Static Analyzer
provided static analysis, and Massif provided heap sampling. A small
`steady_clock` harness was sufficient for the benchmark measurements.

## Dynamic and static analysis

- **ASan, UBSan and integrated LSan:** 22/22 passes after the parser fix, with
  no reported sanitiser errors or leaks on these executions. UBSan was
  configured to fail on its first finding.
- **Memcheck:** The procfs smoke test reported zero errors and zero bytes in
  use at exit, with 1,823 allocations and 1,823 frees. This is allocation volume
  for that smoke run; Massif below measures heap size for the tree command.
- **Static analysis:** Nine Clang-Tidy diagnostics remained in the configured
  run. No diagnostic was emitted by the enabled `clang-analyzer-*` checks.
  The string-view warning in `main.cpp` concerns `data()` passed to
  `from_chars`, which already receives a bounded end pointer. The signed
  bitmask diagnostics concern POSIX `pollfd::revents`. The diagnostic about
  `main` can apply if writing to standard error throws inside the catch
  handler. The remaining items are naming, header or formatting suggestions,
  including the POSIX signal header.

## LLVM source coverage

Coverage combines the application and test binaries, filtered to the
implementation files under `src/`. It does not count headers, test code or
`main.cpp`. See the generated `build/coverage/coverage.txt` for the counts.
[LLVM source-based coverage](https://clang.llvm.org/docs/SourceBasedCodeCoverage.html)

| Module | Line | Function | Branch |
| --- | ---: | ---: | ---: |
| Process metrics | 100.00% | 100.00% | 81.25% |
| Polling loop | 95.00% | 100.00% | 83.33% |
| Process tree | 95.60% | 100.00% | 91.18% |
| Resource report and terminal input | 76.74% | 90.91% | 58.54% |
| Snapshot sampler | 91.03% | 85.71% | 88.89% |
| Procfs reader | 94.37% | 100.00% | 77.78% |
| Stat parser | 90.00% | 100.00% | 80.00% |
| **Total** | **88.87%** | **95.65%** | **75.66%** |

Important untested paths include an actual iterator increment failure partway
through a directory scan, terminal setup and I/O failures, failed `sysconf`
calls and forced kernel PID reuse. A fixture covers a failed directory entry
inspection, and the synthetic snapshot tests cover a changed start time for
the same PID. Neither requires changing kernel settings.

## Bounded fuzz run

The Clang libFuzzer harness feeds the same input to the stat parser, status
parser and command-line parser. Stat parsing exercises the decimal fields.
The five seed files include a valid stat record, truncated stat, overflowing
counter, status text and a NUL-separated command line. With ASan and UBSan,
one cold-corpus run performed **733,480 executions in 11 seconds**. The final
generated corpus contained **429 entries**, about **63 KB**. No crash or
sanitiser finding was reported, and the run produced no failure input.
The saved generated corpus is reused on the next run.
[LLVM libFuzzer](https://llvm.org/docs/LibFuzzer.html)

## Release benchmark results

Environment: Fedora Linux 7.3.11 on an AMD Ryzen 7 6800H, 16 logical CPUs, GCC
15.3.0 Release build, 460 records in each reference snapshot. No CPU pinning
or frequency control was applied. Each row is the median and min–max of
seven timed batches after a warm-up. These are local measurements.

| Operation | Iterations per batch | Median µs/op | Min–max µs/op |
| --- | ---: | ---: | ---: |
| Parse one stat fixture, no file I/O | 20,000 | 2.280 | 2.264–2.543 |
| Compare two captured snapshots | 2,000 | 1.473 | 1.459–1.492 |
| Format one stat record in memory | 10,000 | 0.979 | 0.977–0.987 |
| Construct and print tree to `/dev/null` | 50 | 163.982 | 163.324–177.416 |
| Enumerate live PIDs | 50 | 619.607 | 613.737–713.366 |
| Collect live snapshot | 25 | 9,212.641 | 4,449.242–9,785.466 |

Tree construction and printing are measured together through the existing
interface. The separate stat formatting result does not measure terminal
rendering. Redirecting output keeps terminal rendering out of these timings.

## Linux profiling and bottlenecks

The bounded watch profile used a **100 ms** interval, roughly one second of
runtime, and output redirected to `/dev/null`.

- **perf stat:** 104.72 ms task clock over 0.956 s wall time, 70.37 million
  user-mode cycles, 156.83 million user-mode instructions (about **2.23 IPC**),
  187,521 cache misses, 252,808 branch misses and 174 page faults. The
  user-scoped context-switch counter showed zero. In a separate GNU Time run,
  the process had 11 voluntary and four involuntary context switches.
- **perf record/report:** Hardware sampling and call-stack recording were
  rejected by the host. Flat software CPU-clock sampling at 999 Hz succeeded,
  with 43 samples and zero lost samples. `open`, `read`, stream sentries
  and formatted string extraction were among the leading symbols. The sample
  count is too small for precise cost attribution.
- **strace:** The watch incurred 18,797 calls in the traced run, including
  9,246 reads, 4,644 opens, 4,636 closes and 10 polls. Read, open and close
  made up about **93%** of traced syscall time. Tracing changes execution
  costs and these timings should not be compared directly with untraced runs.
- **Memory:** GNU Time measured **4,704 KiB** peak RSS for a roughly one-second
  watch. Massif measured **162,328 bytes** of peak heap including allocator
  overhead for a separate tree run, excluding stack and non-heap memory.

The measured cost of live snapshot collection is materially larger than
snapshot comparison and formatting in these runs. The syscall profile and
flat samples implicate per-process file I/O and stream parsing. Further
profiling on a longer repeatable workload would be needed before deciding
whether a parser change materially improves total polling cost.

## Reproduce the results

Run from the repository root. Each task uses a separate build directory
where instrumentation or optimisation settings differ.

| Pixi task in the `validation` environment | Purpose and output |
| --- | --- |
| `check` | Build and run the GoogleTest/CTest suite, then repeat under ASan/UBSan with leak detection |
| `test`, `test-unit`, `test-integration` | Run the complete suite or the selected category |
| `test-sanitizers` | Run checks in `build/sanitizers` |
| `test-valgrind` | Run the reader smoke test under Memcheck |
| `static-analysis` | Write `build/validation/clang-tidy.txt` |
| `coverage` | Run the instrumented suite and write `build/coverage/coverage.txt` |
| `fuzz` | Run for about 10 seconds, with generated inputs and artifacts under `build/fuzz` |
| `benchmark` | Print seven-batch Release benchmark summaries |
| `profile`, `profile-record`, `trace` | Run bounded watch profiles with perf or strace. Raw perf and strace files are under `build/benchmark` |
| `profile-memory`, `profile-heap` | Measure watch RSS with GNU Time and profile the tree heap with Massif |

For example, use `pixi run -e validation coverage`. Profiling tasks require
the named system tools and the host's existing tracing or counter permissions.
Run the commands independently when gathering measurements to avoid contention.
LLVM coverage needs compatible Clang, llvm-cov and llvm-profdata versions.

## Findings and next steps

1. **Resolved, correctness:** Reject negative and malformed unsigned stat
   counters. Keep the regression in the routine suite.
2. **Medium, coverage gap:** Add a targeted test for partial enumeration caused
   by an iterator increment failure. The current fixtures prove opening and
   entry-inspection errors. Live PID reuse remains distinct from synthetic
   identity comparison.
3. **Low, robustness:** Review standard-error failure in the top-level catch
   path and exercise terminal setup and restoration failure branches. Watch
   input is checked between reports, so blocked output can delay quitting.
4. **Low, measurement:** Repeat the profiling workload at different system
   process counts before proposing optimisation. A sampling limitation is a
   reason to qualify the evidence; it is not a reason to change host settings.

No unresolved blocking defect was reproduced after the approved fix. The
validation and profiling workflow is in place, with the limitations above.
