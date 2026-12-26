# ProcFS Process Monitor

A Linux process monitor written in C++26. It reads process records from
`/proc`, measures per-process CPU and memory usage, renders the observed
process tree and reports changes between successive snapshots.

The project explores how to collect useful endpoint telemetry from a system
that changes while it is being read. Its focus is parsing kernel interfaces,
matching process identities across samples, handling partial results and
measuring the cost of collection. It is a user-space observability project
and a foundation for future endpoint detection and response (EDR) work.

## Features

- **Resource report:** Show PID, name, state, thread count, CPU usage, virtual
  memory and resident memory.
- **Process tree:** Display observed parent–child relationships from one
  snapshot, with siblings in PID order and separate roots for processes whose
  parents were not observed.
- **Continuous watch:** Refresh at a configurable interval and report newly
  observed PIDs, PIDs no longer observed and changed start times. Warn on
  incomplete scans and avoid lifecycle comparisons across unavailable scans.
- **Metadata reader:** Read command names, status, NUL-separated arguments and
  executable symlink targets. These readers are available in the C++ interface;
  the current CLI views use `stat` records.

## Architecture

```mermaid
flowchart LR
    P["Linux /proc"] --> R["PID discovery and procfs reader"]
    R --> S["PID-sorted snapshot"]
    S --> T["Parent adjacency list"]
    S --> C["Consecutive snapshot comparison"]
    S --> M["CPU and memory calculations"]
    T --> O["CLI output"]
    C --> O
    M --> O
```

**Discovery and parsing.** The reader enumerates positive numeric directories
under `/proc` and reads each PID's `stat` record. The I/O-free parser isolates
the parenthesised command name before splitting the remaining fields, since
the name can contain whitespace, parentheses or newlines. It checks complete
numeric tokens with `std::from_chars` and rejects malformed or out-of-range
values. The reader verifies that the parsed PID matches the path it opened.
Filesystem errors are captured during enumeration, and failed stat reads
mark the snapshot as partial.

**Snapshots and identity.** Each snapshot owns its samples in a vector sorted
by PID. This gives binary-search lookups in O(log n) and allows two snapshots
to be compared by a linear merge in O(n + m) for snapshots of sizes n and m.
Each sample records a `std::chrono::steady_clock` timestamp after the stat
read. The monitor compares both PID and kernel start-time ticks before using
an earlier sample, so a changed start time does not produce a CPU delta across
two process identities.

**Metrics and rendering.** CPU usage is calculated from the change in
cumulative user and system ticks over the actual elapsed sample time, using
`sysconf(_SC_CLK_TCK)`. One fully utilised logical CPU corresponds to 100%.
Virtual memory is converted from bytes to GiB, and resident memory from pages
to MiB using `sysconf(_SC_PAGESIZE)`. A missing baseline or invalid measurement
is shown as `N/A`. The tree builds a parent-to-children adjacency list from
PPIDs and uses a vector-backed stack for depth-first traversal. Visited
samples are tracked so an inconsistent snapshot cannot cause endless traversal.
[Linux `/proc/pid/stat` field reference](https://man7.org/linux/man-pages/man5/proc_pid_stat.5.html)

**Polling and resource ownership.** The watch takes one batch per refresh and
moves it into the previous-snapshot slot for the next iteration. The polling
loop coordinates collection, reporting and waiting through separate callbacks.
The terminal wrapper uses `poll()` to wait between reports and restores the
saved terminal settings when it exits normally or handles a stop signal.
Procfs files use scoped streams, and snapshots own the records consumed by
the metrics and presentation layers.

## Repository layout

| Path | Responsibility |
| --- | --- |
| [`apps/procmon/`](apps/procmon) | CLI mode selection and argument validation |
| [`include/procmon/`](include/procmon) | Reader interface, process types and formatters |
| [`src/procfs/`](src/procfs) | Procfs I/O, enumeration and parsers |
| [`src/metrics/`](src/metrics) | CPU and memory calculations |
| [`src/monitor/`](src/monitor) | Snapshots, polling, reporting and tree traversal |
| [`tests/`](tests) | Unit and integration tests, fixtures and fuzz harness |
| [`benchmarks/`](benchmarks) | Release benchmark harness |
| [`cmake/`](cmake) and [`docs/`](docs) | Validation tooling and engineering reports |

## Build and run

The [Pixi workspace](pixi.toml) targets `linux-64`. You need Linux with a
mounted `/proc` and [Pixi](https://pixi.sh/). Pixi provisions the build tools,
including the C++ compiler, CMake and Ninja. The project requires CMake 3.31
or later and a C++26-capable toolchain. Routine monitoring uses the invoking
user's existing procfs permissions.

From the repository root:

```bash
pixi install --locked
pixi run build
```

The build produces `build/debug/procmon`. Run it from the checkout:

```bash
pixi run run
pixi run ./build/debug/procmon --tree
pixi run ./build/debug/procmon --watch 1000
```

The default report takes two samples with a 100 ms pause. Tree mode takes one
snapshot. Watch mode defaults to 1,000 ms if no interval is supplied, and
CPU usage is `N/A` on its first report. Press `q` to quit without pressing
Enter when using a terminal. Watch mode also stops at end of input.

## Testing and validation

Install the separate GoogleTest environment and run the routine validation
workflow:

```bash
pixi install --locked -e validation
pixi run -e validation check
```

The latest SCRUM-36 retest verified the results below. The
[engineering report](docs/scrum-36-validation.md) and
[gap audit](docs/scrum-36-validation-audit.md) retain earlier measurements and
the pre-fix failures for comparison.

| Check | Verified result |
| --- | --- |
| GoogleTest and CTest | **26/26 passed** with GCC 15.3.0. The Clang 23.1.8 coverage build also passed **26/26**. |
| ASan, UBSan and LSan | **26/26 passed** with no reported sanitiser findings. |
| LLVM source coverage | **90.35% line**, **95.83% function**, **79.41% branch** across implementation files under `src/`. |
| Valgrind Memcheck | The reader smoke test reported **zero errors** and no heap blocks in use at exit. |
| Clang-Tidy and Clang Static Analyser | Both ran through `static-analysis`. Clang-Tidy diagnostics remain; no analyser diagnostic was reported by the enabled checks. |
| libFuzzer | **640,913 executions in 11 seconds** across stat, status and command-line inputs, with no reported crash or sanitiser finding. |
| Linux integration and fault injection | Compared PID relationships and zombie state with `ps`. Exercised process appearance, disappearance and reparenting, permission denial, injected directory and polling failures, output failure and terminal restoration. |
| Bounded stress and soak | **1,148 short-lived processes**, **100 reports** over eight seconds. Observed RSS **4,220–4,608 KiB**, with **3–4 open file descriptors**. |

Three [parser regressions](tests/unit/procfs_test.cpp) capture defects
discovered during validation:

| Malformed input | Earlier behaviour |
| --- | --- |
| `-1` in an unsigned CPU field | An invalid negative counter was accepted as an unsigned value. |
| `R1` in place of `R 1` | Character and integer extraction accepted the missing state/PPID separator. |
| `1+2` in place of `1 2` | Consecutive signed extractions interpreted a single token as separate parent and group IDs. |

All three tests failed on the earlier parser and now pass. They remain enabled
so returning a record for any of these inputs fails the validation suite.

### Pixi tasks

Commands below run from the repository root. Python 3 enables the Linux smoke
tests and helper scripts. Coverage and fuzzing require compatible Clang/LLVM
tools and runtimes on `PATH`. Profiling uses the system's existing tools and
permissions. Extra host tools include `ps` and `strace` for the Linux audit,
`perf` for CPU profiling, and Valgrind, `ms_print` or `/usr/bin/time` for
memory analysis.

| Command | Purpose |
| --- | --- |
| `pixi run -e validation test` | Run the GoogleTest and CTest suite. |
| `pixi run -e validation test-unit` / `pixi run -e validation test-integration` | Run the selected test group. |
| `pixi run -e validation test-sanitizers` | Build and test with ASan, UBSan and leak detection. |
| `pixi run -e validation check` | Run the routine test suite and the sanitised suite. |
| `pixi run -e validation audit-linux` | Run differential, fault injection and bounded stress checks. |
| `pixi run -e validation coverage` | Run LLVM-instrumented tests and write `build/coverage/coverage.txt`. |
| `pixi run -e validation static-analysis` / `pixi run -e validation test-valgrind` | Run static checks or Memcheck. |
| `pixi run -e validation fuzz` | Run the bounded libFuzzer harness using the repository seeds and saved corpus. |
| `pixi run -e validation benchmark` | Build the Release benchmark and report timings. |
| `pixi run -e validation profile` / `pixi run -e validation profile-record` / `pixi run -e validation trace` | Count events, record a flat CPU profile or summarise syscalls. |
| `pixi run -e validation profile-memory` / `pixi run -e validation profile-heap` | Measure watch RSS or sample tree heap allocations. |

Run the focused tasks separately for the full engineering validation pass.
The aggregate `check` task covers routine tests and sanitisers.

## Performance

The Release benchmark was rerun on the current parser with GCC 15.3.0
(`-O3 -DNDEBUG`), Fedora Linux 7.3.11 and an AMD Ryzen 7 6800H with 16 logical
CPUs. Both captured benchmark snapshots held **459 records**. Each row reports
seven batches after a warm-up, with no CPU pinning or fixed frequency.

| Operation | Iterations per batch | Median | Min–max |
| --- | ---: | ---: | ---: |
| Parse one in-memory stat fixture | 20,000 | 0.444 µs | 0.439–0.555 µs |
| Compare two captured snapshots | 2,000 | 0.689 µs | 0.684–0.690 µs |
| Build and print the tree to `/dev/null` | 50 | 79.822 µs | 78.105–100.084 µs |
| Enumerate live PIDs | 50 | 290.207 µs | 287.828–297.971 µs |
| Collect a full live snapshot | 25 | 3.889 ms | 3.854–4.112 ms |

A separate `strace` run used a **100 ms** watch interval for about one second
with output redirected to `/dev/null`. It recorded **9,226 `read`**,
**4,634 `openat`** and **4,626 `close`** calls. Together they accounted for
**94.4% of traced syscall time**. In this workload, collecting the live procfs
records cost substantially more than comparing two collected snapshots.
Tracing perturbs timings, and redirecting output excludes terminal drawing
cost. Neither run establishes an upper bound on refresh latency.

`perf stat` collected counters on the test host. Flat software CPU-clock
sampling also worked, but the 34 samples are too few for precise attribution.
The host restricted hardware sampling and call-stack recording in the earlier
validation run. No settings were changed to enable them.

## Limitations and future work

- **Visibility and races:** A process can terminate during enumeration or
  before its stat record is read. Access restrictions and PID namespace
  visibility can also hide records. Even a scan marked complete is a
  sequential observation. A missing PID is insufficient evidence of an exit.
- **Process relationships:** A PPID link can become stale through reparenting
  or PID reuse between reads. Matching PID and start-time ticks reduces
  identity mistakes for resource deltas; it does not make procfs atomic.
- **Refresh trade-offs:** Shorter intervals increase scan and output work.
  Longer intervals miss more short-lived activity. Scans and printing are
  synchronous, so a slow read or output write can delay a refresh or quit.
- **Validation scope:** Real kernel PID reuse has not been forced, long-duration
  RSS and descriptor stability remain unverified, and some terminal setup and
  restoration failure paths lack deterministic tests.

Future work can use eBPF to observe selected kernel process events and
reconcile them with procfs snapshots. This project supplies the reader,
identity and validation groundwork for that design. The current implementation
contains no eBPF event collector or EDR response features.
