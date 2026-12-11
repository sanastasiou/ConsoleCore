# Changelog

All notable changes to **ConsoleCore** are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [2.0.2] - 2026-12-11

Patch release improving package discoverability across the Arduino Library Manager,
PlatformIO Registry, ESP-IDF Component Registry and GitHub Topics. No public C++ API or
wire-format changes.

### Changed

- **Arduino Library Manager (`library.properties`):** Updated `sentence` and `paragraph` to
  surface the key search terms (`CLI`, `serial`, `shell`, `terminal`, `REPL`, `UART`, `VT100`,
  `autocomplete`, `history`) — Arduino Library Manager indexes those fields directly.
- **PlatformIO Registry (`library.json`):** Expanded `keywords` with `command-line`, `repl`,
  `terminal`, `uart`, `vt100`, `autocomplete`, `history`, `cpp20` and `misra`.
- **ESP-IDF Component Registry (`idf_component.yml`):** Added `tags` (`cli`, `console`,
  `shell`, `repl`, `terminal`, `serial`, `uart`, `parser`, `vt100`, `zero-heap`, `cpp20`,
  `embedded`) for registry tag filtering.
- **GitHub repository metadata:** Expanded repository topics to 20/20 to cover
  serial / shell / terminal / REPL / UART / VT100 / autocomplete / parser discovery.

## [2.0.1] - 2026-12-11

Patch release tightening C++20 static-analysis compliance, zero-heap link verification, and CI
reproducibility following the initial public `v2.0.0` launch and public SonarCloud audit (0 Bugs,
0 Vulnerabilities, 0 Code Smells, 0 Security Hotspots). No public API or wire-format changes.

### Fixed

- **C++20 forwarding & slicing hygiene (`src/ConsoleCore/`):**
  - Replaced `std::forward<Args>(args)...` on non-forwarding fixed template parameters in
    `Callback.h` (`invokeFunction`, `StaticCallback`, `FunctionRef`) with exact
    `static_cast<Args&&>(args)...` reference-collapsing casts (SonarCloud `cpp:S5417`).
  - Eliminated `IntArg<T, M>` → `ArgBase` copy-constructor slicing in `Validators.h` via an
    explicit protected `ArgBase(std::string_view)` constructor (`cpp:S5912`).
  - Renamed local parameter `final` → `finalByte` in `LineEditor.cpp` (`applySequence`) to
    avoid shadowing the C++ contextual keyword (`cpp:S1669`).
  - Parenthesized `((2U * frame) + 1U)` in `History.cpp` for `clang-tidy 21`
    `readability-math-missing-parentheses`.
- **Zero-heap link guard & test hygiene (`test/`):**
  - Added matching sized and unsized poisoned global `operator delete` / `operator delete[]`
    overloads in `test/zero_heap/guard_operator_new.cpp` (`cpp:S1265`) with a new `DELETE`
    negative-control probe in `test/zero_heap/heap_probe.cpp`.
  - Moved the unused-parameter cast before `__builtin_trap()` in
    `test/fuzz/fuzz_history_differential.cpp` (`cpp:S1763`).
  - Switched test IPv4 fixtures in `test/bench/bench_main.cpp` and
    `test/zero_heap/zero_heap_main.cpp` from RFC 1918 (`10.0.0.x`) to RFC 5737 `TEST-NET-1`
    (`192.0.2.x`, `cpp:S1313`).

### Changed

- **CI determinism & supply-chain hardening (`.github/`):**
  - Added a local composite action (`.github/actions/apt-install/action.yml`) that ensures
    Ubuntu archive sources exist on GitHub-hosted runners and retries transient APT mirror errors
    (`Acquire::Retries=3`).
  - Pinned all external GitHub Actions in `ci.yml` and `release.yml` to full 40-character commit
    SHAs (`githubactions:S7637`), migrated SonarCloud scanning to `SonarSource/sonarqube-scan-action`
    with CMake `compile_commands.json`, scoped `contents: write` in `release.yml` strictly to the
    `github-release` job (`S8233`), and locked PlatformIO / ESP-IDF Python installs to
    `--only-binary :all: --require-hashes` requirements files (`S8541` / `S8544`).
  - Added `codecov.yml` excluding `test/**` and `examples/**` so coverage reporting reflects
    library `src/` cleanly at `100.0%`.

## [2.0.0] - 2026-12-10

Initial public release of ConsoleCore: a zero-heap, `printf`-free, C++20 command-console core for
ESP32 and other 32-bit microcontrollers. The whole terminal stack — tokenizer, parsers, validators,
command dispatch, VT100 line editor and packed history ring — runs with **no dynamic allocation, no
exceptions and no RTTI**.

### Added

- **Core console** — `Console<Config>` with bounded `poll()` (watchdog-safe, capped bytes per call),
  `feed()` byte/`std::span` entry points, entry registration, and built-in `help` / `history`.
- **Zero-heap guarantee** — no `new`/`malloc` anywhere in `src/`; enforced at link time in CI with
  `-Wl,--wrap=malloc,calloc,realloc,free` plus deleted global `operator new`, and proven on silicon
  (ESP32-D0WDQ6) with `0 B / 0 B` heap deltas across a hardcore chaos window and a 2,000-command
  endurance soak.
- **Strict, overflow-checked parsers** — `parseInt<T>` (decimal / `0x` / `0b`, no octal trap),
  `parseFloat<T>` (finite by default), `parseBool`, `parseIPv4`, `parseMac`, `parseHexBytes<N>`.
- **Reentrant tokenizer** — `CommandLine<MaxTokens>`, non-mutating and zero-copy, with `"quoted
  strings"` and `\"` / `\\` escapes.
- **Compile-time validated configuration & commands** — `ConsoleConfig` / `MinimalConfig` /
  `FullConfig` and `consteval validateConfig()`; `Cmd` / `Group` / `Bind` / `CommandSet` and the
  `Int` / `Float` / `Bool` / `Enum` / `Str` / `IPv4` / `Mac` / `HexBytes` / `Custom` / `Variadic` /
  `Opt` validators are range-, charset- and arity-checked at compile time.
- **VT100/ANSI line editor** — hardened escape state machine, unique/shared/custom Tab completion,
  and a bidirectional length-framed packed history ring with draft preservation (`0 B` when
  disabled). `Console<Config>` fits inside `<= 256 B` of RAM at `MinimalConfig` and `<= 1024 B` at
  `FullConfig`.
- **`printf`-free output formatting** — `OutputWriter` over any `IOutput` sink for integers, hex,
  fixed-point floats, bool, IPv4, MAC, hex bytes and ANSI colors.
- **Strictly opt-in platform adapters** — `ConsoleCore/ArduinoStream.h` (`ArduinoStreamAdapter` over
  a `Stream&`, e.g. `Serial`) and `ConsoleCore/EspIdfUart.h` (`EspIdfUartAdapter` over a configured
  `uart_port_t`, partial-write safe). Neither is included by `ConsoleCore.h`; the core carries no
  Arduino or ESP-IDF dependency.
- **Dual-mode build** — a namespaced `ConsoleCore::ConsoleCore` CMake target (`add_subdirectory` /
  `FetchContent` / `find_package`) and an ESP-IDF component (`idf_component.yml`, `>=5.0`), plus
  Arduino (`library.properties`) and PlatformIO (`library.json`) package manifests.
- **Examples** — `MinimalConsole`, `BasicUsage`, `DeviceConfigBind` and `MultiInstance`.
- **Verification metrics** — 100.0% line / function / branch coverage of `src/`, 125/125 on-silicon
  HIL checks on both Arduino Core 3.x and ESP-IDF 5.x, ~1.05M clean ASan+UBSan `libFuzzer` runs, and
  ESP32 / ESP32-C3 / ESP32-S3 Flash/RAM size budgets gated in CI. See
  [`docs/BENCHMARKS.md`](https://github.com/sanastasiou/ConsoleCore/blob/main/docs/BENCHMARKS.md).

[Unreleased]: https://github.com/sanastasiou/ConsoleCore/compare/v2.0.2...HEAD
[2.0.2]: https://github.com/sanastasiou/ConsoleCore/compare/v2.0.1...v2.0.2
[2.0.1]: https://github.com/sanastasiou/ConsoleCore/compare/v2.0.0...v2.0.1
[2.0.0]: https://github.com/sanastasiou/ConsoleCore/releases/tag/v2.0.0
