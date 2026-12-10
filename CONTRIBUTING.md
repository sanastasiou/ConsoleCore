# Contributing to ConsoleCore

Thanks for taking the time to contribute! ConsoleCore is a zero-heap C++20 command-console core for
ESP32 and other 32-bit microcontrollers, and it holds itself to a high bar: no dynamic allocation,
no exceptions, no RTTI, and 100% coverage of the `src/` production code.

Before you contribute, read our [Code of Conduct](CODE_OF_CONDUCT.md) — it applies to every
project space, including issues and pull requests. Security vulnerabilities go to
[SECURITY.md](SECURITY.md), never to a public issue. The project is released under the
[MIT License](LICENSE).

## PR-only policy

This project is **PR-only**: there are **no direct pushes** to `main` or to any other branch —
not by contributors, not by maintainers. Every change (code, docs, manifests, CI) arrives through
a Pull Request **from your fork** targeting `main`, and CI must be green before review.

## How to contribute

1. Open an issue (or comment on one) to describe the change before you start, so the design can be
   agreed early.
2. Fork the repo and create a branch off `main` in your fork.
3. Make your change, add or update unit tests under `test/`, and run the quality gates locally
   (below).
4. Open a pull request from your fork's branch against `main`. CI must be green before review.

## Code style

- C++20, compiled `-fno-exceptions -fno-rtti` with `-Wall -Wextra -Wpedantic -Werror`.
- The public CI `static-analysis` job runs `clang-tidy` (warnings as errors) and `cppcheck`
  (`--enable=all`); `.clang-format` is provided in the repo as a local formatting aid.
- Keep the core free of any Arduino or ESP-IDF dependency. Platform glue belongs in the strictly
  opt-in adapter headers under `src/ConsoleCore/`.

## Running the quality gates locally

The public CI runs on free-tier GitHub Actions runners (`ubuntu-latest`), defined in
[`.github/workflows/ci.yml`](https://github.com/sanastasiou/ConsoleCore/blob/main/.github/workflows/ci.yml).
To reproduce the core checks on your machine you need CMake (>= 3.16), Ninja, GCC **and** Clang
C++20 toolchains, `gcovr`, `clang-format`, `clang-tidy`, `cppcheck`, and optionally PlatformIO.
The commands below mirror the CI jobs one-to-one:

```sh
# native-and-coverage: GCC C++20 build of the library + unit tests, coverage-instrumented
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-std=c++20 -fno-exceptions -fno-rtti -O0 --coverage" \
  -DCMAKE_EXE_LINKER_FLAGS="--coverage" \
  -DCONSOLECORE_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure

# Coverage of src/ (gcovr) — the gate fails under 100% line / function / branch coverage
gcovr --root . --filter 'src/' --exclude-unreachable-branches \
  --fail-under-line 100 --fail-under-function 100 --fail-under-branch 100 --print-summary

# asan-ubsan-fuzz: the same build under Clang ASan + UBSan, then the unit tests again
cmake -S . -B build-asan -G Ninja \
  -DCONSOLECORE_BUILD_TESTS=ON -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_CXX_FLAGS="-std=c++20 -fno-exceptions -fno-rtti -fsanitize=address,undefined -fno-omit-frame-pointer -g" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure

# static-analysis: clang-format, clang-tidy (warnings as errors), cppcheck --enable=all
clang-format --dry-run --Werror $(find src test -name '*.cpp' -o -name '*.h')
find src -name '*.cpp' -print0 | xargs -0 clang-tidy --quiet -warnings-as-errors='*' \
  -- -std=c++20 -fno-exceptions -fno-rtti -Isrc
cppcheck --enable=all --error-exitcode=1 --inline-suppr \
  -std=c++20 -Isrc --suppress=missingIncludeSystem src

# arduino-and-platformio: registry tarball sanity (PlatformIO is optional)
pio pkg pack . -o /tmp   # packs the registry tarball using library.json "export"
```

## Pull request checklist

- [ ] No `new`/`malloc` introduced into `src/` (the link-time zero-heap proof must stay green).
- [ ] New code is covered (line / function / branch coverage of `src/` stays at 100%).
- [ ] `clang-format`, `clang-tidy` and `cppcheck` are clean.
- [ ] `arduino-lint --compliance strict` passes on the Arduino manifest.
- [ ] All five version-bearing files are in sync on `version`: `library.properties`,
      `library.json`, `idf_component.yml`, `CMakeLists.txt` (`project(... VERSION ...)`), and
      `src/ConsoleCore.h` (`CONSOLE_CORE_VERSION`).
- [ ] `CHANGELOG.md` updated under `[Unreleased]` if the change is user-facing.

## Reporting security issues

Please do **not** open a public issue for a security vulnerability — see [SECURITY.md](SECURITY.md).

## Licensing & contributions

By contributing, you certify that you have the legal right to license your contributions under
the project's [MIT License](LICENSE), and you grant that license for every submission. No
third-party or copyleft (GPL/LGPL/SSPL-style) code may be added to `src/` without prior
maintainer approval and explicit attribution in the same pull request.