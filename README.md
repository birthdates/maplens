# maplens

[![CI](https://github.com/birthdates/maplens/actions/workflows/ci.yml/badge.svg)](https://github.com/birthdates/maplens/actions/workflows/ci.yml)
![C++20](https://img.shields.io/badge/C%2B%2B-20-6366f1?logo=cplusplus&logoColor=white)
![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue.svg)

**maplens** is a zero-dependency C++20 linker map & binary bloat analyzer with an embedded HTTP server and interactive web dashboard. It parses **GNU `ld`**, **LLVM `lld`**, and **Apple `ld64`** `.map` files, demangles C++ Itanium ABI symbols, detects template instantiation bloat, tracks Flash/RAM memory region budgets, and diffs release snapshots for CI regression gating.

![maplens dashboard preview](docs/images/dashboard-preview.svg)

## Features

- **Multi-linker parser (C++20):** Auto-detects GNU `ld`, LLVM `lld`, and Apple `ld64` linker map formats.
- **Itanium ABI demangling:** Demangles C++ symbols via `abi::__cxa_demangle` (including Mach-O leading underscore normalization).
- **Memory region budgets:** Computes real utilization percentages against linker script `FLASH` / `RAM` regions.
- **Template bloat clustering:** Groups instantiated templates (e.g. `dsp::Fft<T>`, `std::vector<T>`) to expose hidden code-size multiplication.
- **Snapshot diffing & CI gating:** Compare baseline vs. candidate `.map` files with `--fail-over BYTES`, outputting terminal tables, JSON, or Markdown PR summaries.
- **Interactive web UI:** Self-contained dashboard served directly by `maplens serve` with live search, category filtering, library/namespace/object breakdowns, diff view, and custom `.map` file upload.

![maplens snapshot diff preview](docs/images/diff-preview.svg)

## Quick Start

```bash
make run
```

This builds `build/maplens` with `-std=c++20 -O2` and launches the dashboard at `http://127.0.0.1:8765/` preloaded with sample firmware and arm64 game engine linker maps.

## CLI Usage

```bash
# Build & run unit tests
make all test

# Inspect a linker map (table | json | markdown)
./build/maplens analyze samples/firmware_v1.map --top 15
./build/maplens analyze samples/game_engine_arm64.map --format json

# Compare two builds and emit a Markdown PR summary
./build/maplens diff samples/firmware_v1.map samples/firmware_v2.map --format markdown

# Fail CI if total binary size grows by more than 8 KiB
./build/maplens diff samples/firmware_v1.map samples/firmware_v2.map --fail-over 8192
```

## HTTP API (when running `maplens serve`)

| Endpoint | Description |
|---|---|
| `GET /api/health` | Health check (`{"status":"ok"}`) |
| `GET /api/samples` | List built-in `.map` samples |
| `GET /api/sample?name=firmware_v1.map` | Analyze a sample and return JSON |
| `GET /api/diff?baseline=firmware_v1.map&candidate=firmware_v2.map` | Diff two samples |
| `POST /api/analyze?name=custom.map` | Upload and analyze raw `.map` text |

## License

Licensed under the [GNU General Public License v3.0](LICENSE).
