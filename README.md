# ConsoleCore

**Zero-heap C++20 command console core for ESP32 and other 32-bit microcontrollers.**

![ConsoleCore Interactive Demo](https://raw.githubusercontent.com/sanastasiou/ConsoleCore/main/docs/demo/consolecore-demo.gif)

[![CI](https://github.com/sanastasiou/ConsoleCore/actions/workflows/ci.yml/badge.svg)](https://github.com/sanastasiou/ConsoleCore/actions/workflows/ci.yml)
[![SonarCloud Quality Gate](https://sonarcloud.io/api/project_badges/measure?project=sanastasiou_ConsoleCore&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=sanastasiou_ConsoleCore)
[![Codecov](https://codecov.io/gh/sanastasiou/ConsoleCore/branch/main/graph/badge.svg)](https://codecov.io/gh/sanastasiou/ConsoleCore)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://isocpp.org/)
[![Zero-Heap](https://img.shields.io/badge/heap-0_B-brightgreen.svg)](https://github.com/sanastasiou/ConsoleCore/blob/main/docs/BENCHMARKS.md)
[![Arduino](https://img.shields.io/badge/Arduino-Core_3.x-00979D.svg)](library.properties)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-Compatible-orange.svg)](library.json)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.x-blue.svg)](idf_component.yml)

No dynamic allocation, no exceptions, no RTTI, no `printf`. The whole terminal stack — tokenizer,
parsers, validators, command dispatch, VT100 line editor and packed history ring — runs inside a
fixed, compile-time-bounded footprint: `Console<Config>` costs `<= 256 B` of RAM at `MinimalConfig`
and `<= 1024 B` at `FullConfig`. The core has **no** Arduino or ESP-IDF dependency; the strictly
opt-in adapters `ConsoleCore/ArduinoStream.h` and `ConsoleCore/EspIdfUart.h` bind a `Stream&` (e.g.
`Serial`) or a configured UART port to a `Console` in one line, and are never pulled in by
`ConsoleCore.h`. The build is dual-mode: a `ConsoleCore::ConsoleCore` CMake target (`add_subdirectory`
/ `FetchContent` / `find_package`) and an ESP-IDF component (`idf_component.yml`, `>=5.0`).

## Quick start

### Arduino Core 3.x

```cpp
#include <Arduino.h>
#include <ConsoleCore.h>
#include <ConsoleCore/ArduinoStream.h>

namespace {
ConsoleCore::ArduinoStreamAdapter serialIo{Serial};
ConsoleCore::Console<ConsoleCore::FullConfig> console{"> "};

constexpr auto kCli = ConsoleCore::CommandSet(
    ConsoleCore::Cmd("hello", "Say hello", ConsoleCore::Args(),
                     [](ConsoleCore::OutputWriter& o) { o.println("hello, world"); }));
}  // namespace

void setup() {
    Serial.begin(115200);
    ConsoleCore::attach(console, serialIo);   // binds Serial as both IInput and IOutput
    console.add(kCli);
    console.printPrompt();
}

void loop() {
    static_cast<void>(console.poll());        // <= maxBytesPerPoll bytes per call: watchdog-safe
}
```

### ESP-IDF 5.x

```cpp
#include <driver/uart.h>
#include "ConsoleCore.h"
#include "ConsoleCore/EspIdfUart.h"

extern "C" void app_main(void) {
    static const uart_config_t uartConfig = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .rx_flow_ctrl_thresh = 0,
        .source_clk = UART_SCLK_DEFAULT,
    };
    static_cast<void>(uart_param_config(UART_NUM_0, &uartConfig));
    static_cast<void>(uart_driver_install(UART_NUM_0, 1024, 0, 0, nullptr, 0));

    ConsoleCore::EspIdfUartAdapter uart{UART_NUM_0};
    ConsoleCore::Console<ConsoleCore::FullConfig> console{"> "};
    ConsoleCore::attach(console, uart);
    static_cast<void>(console.add(ConsoleCore::CommandSet(
        ConsoleCore::Cmd("status", "Print status", ConsoleCore::Args(),
                         [](ConsoleCore::OutputWriter& o) { o.println("status: ok"); }))));
    console.printPrompt();

    for (;;) {
        static_cast<void>(console.poll());
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}
```

### PlatformIO

```ini
; platformio.ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps = sanastasiou/ConsoleCore@^2.0.0
build_flags = -std=gnu++20
```

### CMake `FetchContent`

```cmake
include(FetchContent)
FetchContent_Declare(ConsoleCore
    GIT_REPOSITORY https://github.com/sanastasiou/ConsoleCore.git
    GIT_TAG        v2.0.0)
FetchContent_MakeAvailable(ConsoleCore)

add_executable(app main.cpp)
target_compile_features(app PRIVATE cxx_std_20)
target_compile_options(app PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(app PRIVATE ConsoleCore::ConsoleCore)
```

Try it in your browser with [Wokwi](https://wokwi.com) — the ESP32 dev-board simulator config lives
in [`wokwi.toml`](https://github.com/sanastasiou/ConsoleCore/blob/main/wokwi.toml) (paired with
[`diagram.json`](https://github.com/sanastasiou/ConsoleCore/blob/main/diagram.json)).

## The idea in one block

```cpp
#include <ConsoleCore.h>

ConsoleCore::CommandLine<ConsoleCore::FullConfig.maxTokens> cmd;
if (cmd.tokenize(R"(net ip 192.168.4.1)") == ConsoleCore::TokenizeError::Ok) {
    if (const auto ip = ConsoleCore::parseIPv4(cmd.token(2U))) {
        out.println("ip = ", *ip);   // OutputWriter over any IOutput sink
    }
}
```

## Modules

| Module | Header | What it gives you |
|---|---|---|
| Config | `ConsoleCore/Config.h` | `ConsoleConfig`, `MinimalConfig`, `FullConfig`, `consteval validateConfig()` |
| Callback | `ConsoleCore/Callback.h` | `StaticCallback<Sig, InlineBytes>` (inline storage, compile error on overflow), `FunctionRef<Sig>` |
| Output | `ConsoleCore/Output.h` | `IOutput`, `IInput`, `OutputWriter` (integers, hex, fixed-point float, bool, IPv4, MAC, hex bytes, ANSI colors, `print(...)`/`println(...)`) |
| Parsers | `ConsoleCore/Parsers.h` | `parseInt<T>` (dec/`0x`/`0b`, overflow-checked, no octal), `parseFloat<T>` (finite by default), `parseBool`, `parseIPv4`, `parseMac`, `parseHexBytes<N>` |
| Enum | `ConsoleCore/Enum.h` | `EnumTraits<E>` + `consteval makeEnumMap<E>`, `parseEnum`, `enumToString`, `writeEnumOptions` |
| CommandLine | `ConsoleCore/CommandLine.h` | `CommandLine<MaxTokens>`: non-mutating, reentrant, zero-copy tokenizer with `"quoted strings"` and `\"` / `\\` escapes |
| Validators | `ConsoleCore/Validators.h` | `Int`, `Float`, `Bool`, `Enum`, `Str`, `IPv4`, `Mac`, `HexBytes`, `Custom`, `Variadic`, `Opt`, `Args(...)`: compile-time checked ranges, steps, charsets and arity |
| Command | `ConsoleCore/Command.h` | `Cmd` / `Group` / `Bind` / `CommandSet` (all `consteval`-validated), typed auto-dispatch, member-handler contexts, `help` and completion |
| History | `ConsoleCore/History.h` | `History<Config>`: bidirectional length-framed packed ring with draft preservation, `0 B` when disabled |
| LineEditor | `ConsoleCore/LineEditor.h` | `LineEditor<Config>`: VT100/ANSI editing, hardened escape state machine, 2-pass zero-heap Tab completion |
| Console | `ConsoleCore/Console.h` | `Console<Config>`: transport (`IInput`/`IOutput`), bounded `poll()`, `feed()`, entry registration, `help` / `history` built-ins |
| Arduino adapter (opt-in) | `ConsoleCore/ArduinoStream.h` | `ArduinoStreamAdapter` (`IInput`+`IOutput` over a `Stream&`) + `ConsoleCore::attach(console, adapter)` |
| ESP-IDF adapter (opt-in) | `ConsoleCore/EspIdfUart.h` | `EspIdfUartAdapter` (`IInput`+`IOutput` over a `uart_port_t`, partial-write safe) + `ConsoleCore::attach(console, adapter)` |

Examples: [`examples/BasicUsage`](https://github.com/sanastasiou/ConsoleCore/blob/main/examples/BasicUsage/BasicUsage.ino),
`examples/MinimalConsole`, `examples/DeviceConfigBind` and `examples/MultiInstance` (two consoles on
`Serial` + `Serial1`). ESP-IDF:
[`extras/esp-idf-example`](https://github.com/sanastasiou/ConsoleCore/blob/main/extras/esp-idf-example).

## On-silicon proof & benchmarks

Numbers measured on a physical **ESP32-D0WDQ6** (rev v1.0) over UART0 at 115200 baud — Arduino Core
3.3.9 and ESP-IDF 5.5.4 — with size budgets enforced in CI. Full methodology in
[`docs/BENCHMARKS.md`](https://github.com/sanastasiou/ConsoleCore/blob/main/docs/BENCHMARKS.md).

**Zero-heap, on silicon (chaos + 2,000-command endurance soak):**

| Metric | Arduino Core 3.x | ESP-IDF 5.x |
|---|---|---|
| Functional HIL suite | **125 checks, 0 failures** | **125 checks, 0 failures** |
| `free_heap` / `min_free_heap` delta (chaos window) | **0 B / 0 B** | **0 B / 0 B** |
| `free_heap` / `min_free_heap` delta (2,000-cmd soak) | **0 B / 0 B** | **0 B / 0 B** |
| Panic / WDT / heap-corruption signatures | **0** | **0** |

**Real per-operation latency — `esp_timer_get_time()` p50 / p99 (µs):**

| Scenario | Arduino p50 / p99 | ESP-IDF p50 / p99 |
|---|---|---|
| `Console<MinimalConfig>::feed` plain ASCII line | 12 / 12 | 24 / 25 |
| `Console<FullConfig>::feed` plain ASCII line | 28 / 28 | 53 / 53 |
| `Console<FullConfig>::feed` VT100 cursor-edit line | 34 / 35 | 66 / 66 |
| tokenize + typed parse + dispatch | 82 / 82 | 113 / 114 |
| `Bind()` get + validated set | 99 / 99 | 118 / 118 |

**Flash / RAM cost of the library over an empty sketch (CI, `size`-accurate ELF deltas):**

| Board | `MinimalConfig` Flash / RAM | `FullConfig` Flash / RAM |
|---|---|---|
| ESP32 (`esp32dev`) | +7,028 B / +256 B | +16,572 B / +1,008 B |
| ESP32-C3 (`esp32c3`) | +7,432 B / +264 B | +17,140 B / +1,008 B |
| ESP32-S3 (`esp32s3`) | +6,724 B / +256 B | +15,516 B / +1,008 B |

Zero-allocation for every transient call is proven at **link time** in CI via
`-Wl,--wrap=malloc,calloc,realloc,free` plus deleted global `operator new`.

## Quality gates

Every change is checked on free-tier GitHub Actions runners (`ubuntu-latest`): GCC C++20
(`-fno-exceptions -fno-rtti`) unit tests plus a CMake `FetchContent` external-consumer smoke
build, **100.0% line / function / branch coverage** of `src/` (`gcovr`), a Clang ASan + UBSan
build with a `libFuzzer` smoke (≥ 30,000 runs across three targets), `clang-tidy` (warnings as
errors) + `cppcheck --enable=all`, `arduino-lint --compliance strict`, PlatformIO multi-target
cross-compilation (ESP32 / ESP32-C3 / ESP32-S3) with a clean `pio pkg pack` archive check, an
ESP-IDF component-manifest + CMake package check, and — when `SONAR_TOKEN` is set — a
SonarCloud quality gate.

The extended hardware and fuzz verification — the `-Wl,--wrap` link-time zero-heap proof with
negative controls, the compile-fail suite for every `consteval` / `static_assert` rule, the
~1.05M-iteration clean ASan + UBSan `libFuzzer` soak, the ELF Flash/RAM size budgets, and the
real ESP32 HIL runs — is verified and documented in
[`docs/BENCHMARKS.md`](https://github.com/sanastasiou/ConsoleCore/blob/main/docs/BENCHMARKS.md).

## Documentation

- [Benchmarks & on-silicon proofs](https://github.com/sanastasiou/ConsoleCore/blob/main/docs/BENCHMARKS.md)
- [Changelog](CHANGELOG.md)
- [Contributing](https://github.com/sanastasiou/ConsoleCore/blob/main/CONTRIBUTING.md)
- [Security policy](https://github.com/sanastasiou/ConsoleCore/blob/main/SECURITY.md)
- [Code of Conduct](https://github.com/sanastasiou/ConsoleCore/blob/main/CODE_OF_CONDUCT.md)

## Credits & Attributions

**`src/` contains zero third-party runtime dependencies.** ConsoleCore is a self-contained C++20
library (compiled static core with header-only opt-in platform adapters) built exclusively on the C++20 standard and the compiler toolchain — no vendored
libraries, no copyleft code, nothing downloaded at build or run time. Everything below is a
standard, ecosystem, tool, or service the project *uses* (build, CI, documentation,
distribution) — never something shipped inside `src/`:

- **Standards & conventions:** [Semantic Versioning 2.0.0](https://semver.org/) and
  [Keep a Changelog v1.1.0](https://keepachangelog.com/en/1.1.0/) (applied in
  [`CHANGELOG.md`](CHANGELOG.md)); the [Contributor Covenant v2.1](https://www.contributor-covenant.org/)
  (CC BY 4.0) and [Mozilla's community participation guidelines](https://www.mozilla.org/en-US/about/governance/policies/participation/)
  shape our [Code of Conduct](https://github.com/sanastasiou/ConsoleCore/blob/main/CODE_OF_CONDUCT.md).
- **Microcontroller ecosystems:** Espressif [ESP-IDF](https://github.com/espressif/esp-idf) and
  [Arduino-ESP32](https://github.com/espressif/arduino-esp32); the [PlatformIO](https://platformio.org/)
  ecosystem and the [pioarduino](https://github.com/pioarduino/platform-espressif32)
  `platform-espressif32` fork; [Arduino](https://www.arduino.cc/) and
  [arduino-lint](https://github.com/arduino/arduino-lint) for library compliance;
  [esptool](https://github.com/espressif/esptool) for flashing ESP32 targets.
- **Build & simulation:** [CMake](https://cmake.org/), [Wokwi](https://wokwi.com/) (in-browser
  ESP32 simulator), PlatformIO Core.
- **Compilers & analyzers:** [GCC](https://gcc.gnu.org/), [LLVM/Clang](https://clang.llvm.org/)
  (`clang-tidy`, `clang-format`, ASan, UBSan, `libFuzzer`), [Cppcheck](https://cppcheck.sourceforge.io/)
  (with its MISRA addon), and [gcovr](https://gcovr.org/) for coverage.
- **Services & badges:** [SonarCloud](https://sonarcloud.io/), [Codecov](https://codecov.io/),
  [Shields.io](https://shields.io/) badges.
- **GitHub Actions** used in
  [`.github/workflows/`](https://github.com/sanastasiou/ConsoleCore/tree/main/.github/workflows):
  `actions/checkout`, `actions/setup-python`, `arduino/arduino-lint-action`,
  `codecov/codecov-action`, `SonarSource/sonarqube-scan-action`,
  `softprops/action-gh-release`.

## License

Released under the [MIT License](LICENSE).
