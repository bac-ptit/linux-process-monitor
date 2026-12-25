# Linux Process Monitor

## Objective

A learning project for Linux systems programming and EDR development, focused on
understanding Linux internals, process management, and low-level system programming.
The repository currently contains only the project foundation; no monitoring
functionality is implemented yet.

## Development Toolchain

- Language: C++26
- Compilers: GCC, Clang
- Build system: CMake + Ninja
- Debugger: GDB
- Formatting / static analysis: clang-format, clang-tidy
- Environment management: Pixi (conda-forge)
- IDE: JetBrains CLion

## Environment Setup

Install [Pixi](https://pixi.sh/) and resolve the development environment:

```bash
pixi install
```

Activate the environment or run individual tasks through Pixi:

```bash
pixi shell
# or
pixi run <task>
```

All configuration, building, formatting, analysis, and execution must happen
inside the Pixi environment.

## Build Instructions

Debug is the default configuration:

```bash
pixi run configure
pixi run build
pixi run run
```

Other configurations are available via CMake presets (`debug`, `release`,
`relwithdebinfo`) inside the Pixi environment:

```bash
cmake --preset release
cmake --build --preset release
```

Maintenance tasks:

```bash
pixi run format
pixi run format-check
pixi run lint
pixi run clean
```

## Directory Structure

```text
apps/procmon/       Application entry point
include/procmon/    Public headers (reserved)
src/procfs/         ProcFS implementation (reserved)
src/monitor/        Monitoring implementation (reserved)
src/metrics/        Metrics implementation (reserved)
tests/unit/         Unit tests (reserved)
tests/integration/  Integration tests (reserved)
tests/fixtures/     Test fixtures (reserved)
benchmarks/         Benchmarks (reserved)
docs/               Documentation (reserved)
cmake/              CMake helpers (reserved)
build/              Local build directories (ignored)
```
