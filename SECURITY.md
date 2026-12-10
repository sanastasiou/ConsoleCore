# Security Policy

## Supported versions

ConsoleCore follows Semantic Versioning. Security fixes are applied to the latest release line.

| Version | Supported          |
| ------- | ------------------ |
| 2.0.x   | :white_check_mark: |
| < 2.0   | :x:                |

## Reporting a vulnerability

Please report security vulnerabilities **privately** rather than in a public issue:

- Open a [draft security advisory](https://github.com/sanastasiou/ConsoleCore/security/advisories/new), or
- email the maintainer at `stef.anastasiou@protonmail.ch`.

Include the version you are on, a minimal reproduction, and the toolchain (compiler and Arduino
Core / ESP-IDF release) where possible. You should receive a response within a few business days.
Please avoid disclosing the issue publicly until a fix is available.

## Relevant attack surface

ConsoleCore is designed for constrained, long-running embedded deployments that take untrusted input
from a serial/UART console:

- **Zero dynamic allocation** — nothing in `src/` calls `new`/`malloc`, so the console cannot be
  driven into heap exhaustion or fragmentation by hostile input; every buffer is bounded by
  compile-time configuration. This is enforced at link time in CI and proven on silicon.
- **Strict, overflow-checked parsers** — integer, float, IPv4, MAC and hex-byte parsing reject
  overflow, trailing junk and (for integers) octal traps rather than silently mis-parsing.
- **Bounded, reentrant tokenizer** — `CommandLine<MaxTokens>` never allocates and cannot be pushed
  past its token count; unterminated quotes and malformed escape sequences are handled explicitly.
- **Hardened VT100 escape state machine** — malformed / truncated / interleaved CSI and SS3 escape
  sequences and control bytes are covered by continuous fuzzing (ASan + UBSan, `libFuzzer`).
- **No `printf`, no exceptions, no RTTI** — removes an entire class of format-string and unwind
  issues from the console path.

## Security-relevant CI

Every pull request runs the sanitizer suite (AddressSanitizer + UndefinedBehaviorSanitizer) and a
`libFuzzer` smoke run against the parser, history and console entry points, in addition to the full
native test suite and a 100% `src/` coverage gate.
