# Changelog

All notable changes to **ConsoleCore** are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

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

[Unreleased]: https://github.com/sanastasiou/ConsoleCore/compare/v2.0.0...HEAD
[2.0.0]: https://github.com/sanastasiou/ConsoleCore/releases/tag/v2.0.0
