# ConsoleCore v2.0 — Benchmarks & On-Silicon Proofs

Numbers measured on real hardware and in CI, per milestone. Nothing here is
simulated: HIL rows come from driving a physical ESP32 over UART0 at 115200
baud; size rows come from `size`-accurate ELF section deltas; latency rows come
from `esp_timer_get_time()` on-chip and `-O2` native `steady_clock` medians.

## Silicon & toolchain

| Item | Value |
|---|---|
| HIL target | ESP32-D0WDQ6 (revision v1.0), dual core @ 240 MHz, 40 MHz crystal, USB-UART via CP2102 bridge |
| Arduino target firmware | Arduino Core (ESP32) 3.3.9 on pioarduino `Espressif 32` platform 55.3.39, GCC (xtensa-esp-elf) 14.2.0 |
| ESP-IDF target firmware | ESP-IDF 5.5.4 (same PlatformIO platform), GCC (xtensa-esp-elf) 14.2.0 |
| Flash / serial tooling | esptool v5.3.0, pyserial 3.5, Python 3.12 |
| CI size cross-builds | pioarduino `Espressif 32` 55.3.313, Arduino Core 3.3.13, GCC (xtensa-esp-elf) 14.4.0, boards `esp32dev` / `esp32c3` / `esp32s3` |

The bench port and the HIL target identity are never baked into library
sources: the HIL test runner takes them as CLI flags / env vars
(`CONSOLECORE_HIL_PORT`, `CONSOLECORE_HIL_MAC`) and fail-closes via an
`esptool read-mac` guard before any flash or serial open.

## On-silicon zero-heap & hardcore chaos proof (HIL, Issue #18)

Both frameworks ran the identical suite: functional UART0 checks (VT100 CSI +
DECCKM SS3 editing, Delete/Backspace/Home/End, Ctrl-C/Ctrl-U, CR/LF/CRLF
single-submit, Tab completion unique/shared/custom, history ring + draft
preservation, quoted strings/escapes, every built-in parser/validator and
Bind + error paths), then hardcore wire-level chaos: ≥ 50 KB NUL/control/
high-bit/PRNG binary garbage, malformed/truncated/interleaved CSI & SS3 escape
storms, 1-byte trickle + 10 KB zero-delay burst floods (RX FIFO overrun
stress), parser/editor boundary torture, Tab-spam, 50 pushes that wrap the
10-entry history storage ring (5×) with `Up × 20` clamping at the oldest
surviving entry, mid-line port disconnect/reconnect and a hard DTR/RTS reset — then a
**2,000-command endurance soak** with recovery checks after every phase.

Both heap windows are bracketed and asserted independently on silicon —
`free_heap` AND the monotonic `min_free_heap` low-water mark. A `0 B / 0 B`
delta across chaos + 2,000-command soak proves zero net heap leak and zero new
low-water excursion below the post-boot watermark (while zero-allocation proof
for every individual transient call is enforced at link time in CI via
`-Wl,--wrap=malloc,calloc,realloc,free` plus deleted global `operator new`):

| Metric | Arduino Core 3.x | ESP-IDF 5.x |
|---|---|---|
| Suite result | **125 checks, 0 failures** | **125 checks, 0 failures** |
| Raw UART capture scanned for panics | 529,316 B | 573,189 B |
| `free_heap` before → after chaos window (first chaos phase → pre-reset) | 265,808 → 265,808 B | 295,048 → 295,048 B |
| `min_free_heap` before → after chaos window | 260,080 → 260,080 B | 290,592 → 290,592 B |
| `free_heap` before → after 2,000-cmd soak | 265,808 → 265,808 B | 295,048 → 295,048 B |
| `min_free_heap` before → after 2,000-cmd soak | 260,080 → 260,080 B | 290,592 → 290,592 B |
| Heap deltas (chaos window / soak) | **0 B / 0 B** | **0 B / 0 B** |
| `uxTaskGetStackHighWaterMark` after full run | 5,132 B free (8 KB loopTask) | 4,584 B free (8 KB console task) |
| Panic / WDT / heap-corruption signatures | **0** | **0** |
| Functional recovery after every chaos phase | 100% | 100% |
| Wall clock build + flash + full suite (bench host) | 1 m 25 s | 1 m 57 s |

After the PR-review rework the suite is fully falsifiable on silicon: every
check asserts a real observable (zero empty-needle or literal-`True` checks —
`stats` requires positive parsed heap/stack fields and every `BENCH` row
asserts `p50 > 0` and `p99 >= p50`), command-reply checks strip the echoed
command line via `reply_body()` (failing closed on missing line breaks) so
echoed input can never mask a handler error, and every negative validator check
sends valid arity and asserts the validator-specific error string (including
`Charset::Hostname`, `Str` length, `Custom`, `MacAddr`, `HexBytes`, and
`Variadic` `maxCount` alongside `Int`, `Float`, `Bool`, `Enum`, `IPv4`, and
`readOnly`). The quote/escape boundary torture line is
captured and asserted to reject non-hex input cleanly and return to the prompt,
the wired status check matches the firmware's real `stats` reply and drives
`--inject-bad-expect` red (exit 1) on the board — and the runner *attributes*
that red: the live negative control exited 1 with `status command ok` as its
exactly-one failed check, so an unrelated failure can no longer mask a broken
injection. History torture is a real proof, not a key-mash: after the 50 pushes
that evict `cfg port 2000..2039`, the `Up × 20` burst is captured and asserted
never to recall the evicted earliest entry, and its clamped result is submitted
and asserted to execute `port = 2040` — the oldest surviving ring entry: recall
clamps there (History: "False when empty or already at the oldest"), it does not
wrap back to the newest. Up/Down history recall and draft restoration are
asserted per key press with a non-prefix draft that is then proven executed, and
every post-chaos recovery probe captures and asserts the Up-arrow history recall
echo (`stats`) on the wire before sending Ctrl-C.
In the mid-line disconnect/reconnect chaos phase, a partial `cfg port 777` line
(without CR) is typed and its echoed bytes are read and asserted on the wire
before closing the port with `termios.HUPCL` cleared (`keep_alive=True`) and
reopening with `reset=False` (lowering RTS before DTR so the CP2102 auto-reset
circuit never enters the `EN=0` state): on silicon the MCU stays alive with
zero `HIL_READY` reboot, sending `\r` executes `port = 777` cleanly (verified
via Bind readback), proving in-flight `LineEditor` buffer preservation across a
host UART disconnect/reconnect — followed by an explicit Phase 6b DTR/RTS hard
reset (`close()` → `open(reset=True)`) asserting `HIL_READY` and full recovery.
Each `--transcript` capture contains both the pre-disconnect (`HIL_READY`,
`cfg port 777` partial echo) and post-reconnect (`port = 777`, `BENCH`) bytes
in the same file (first open truncates, reopens append).

Panic scan = zero occurrences of `Guru Meditation`, `Backtrace:`,
`Task watchdog`, `CORRUPT HEAP`, `abort()`, `assert failed`,
`LoadProhibited`, `StoreProhibited`, `InstrFetchProhibited` in the full raw
UART capture of the run.

## Real ESP32-D0WDQ6 latency — `esp_timer_get_time()` p50/p99 (µs per operation)

On-chip microbenchmarks (32 batches, warm-up excluded; scenario = one full
line fed through the console, or one parse+dispatch, as reported by the `bench`
command):

| Scenario | Arduino Core 3.x p50 / p99 | ESP-IDF 5.x p50 / p99 |
|---|---|---|
| `Console<MinimalConfig>::feed` plain ASCII line | 12 / 12 | 24 / 25 |
| `Console<FullConfig>::feed` plain ASCII line | 28 / 28 | 53 / 53 |
| `Console<FullConfig>::feed` VT100 cursor-edit line | 34 / 35 | 66 / 66 |
| tokenize + typed parse + dispatch | 82 / 82 | 113 / 114 |
| `Bind()` get + validated set | 99 / 99 | 118 / 118 |

## Flash & RAM ELF delta vs empty sketch (CI, ESP32 / ESP32-C3 / ESP32-S3)

`size`-accurate allocated-section deltas of each probe sketch over the empty
stub sketch on the same board/framework (Flash = `.text` + `.rodata`,
RAM = `.data` + `.bss`), enforced inclusively by the ELF size-budget gate
(all nine rows `BUDGET OK`):

| Board | Sketch | Flash delta | RAM delta |
|---|---|---|---|
| ESP32 (`esp32dev`) | `MinimalConfig` probe | +7,028 B | +256 B |
| ESP32 (`esp32dev`) | `FullConfig` probe | +16,572 B | +1,008 B |
| ESP32 (`esp32dev`) | `BasicUsage` example | +19,192 B | +1,000 B |
| ESP32-C3 (`esp32c3`) | `MinimalConfig` probe | +7,432 B | +264 B |
| ESP32-C3 (`esp32c3`) | `FullConfig` probe | +17,140 B | +1,008 B |
| ESP32-C3 (`esp32c3`) | `BasicUsage` example | +19,738 B | +1,024 B |
| ESP32-S3 (`esp32s3`) | `MinimalConfig` probe | +6,724 B | +256 B |
| ESP32-S3 (`esp32s3`) | `FullConfig` probe | +15,516 B | +1,008 B |
| ESP32-S3 (`esp32s3`) | `BasicUsage` example | +18,028 B | +1,016 B |

`sizeof` measured with the Xtensa toolchain (`-fsyntax-only` instantiation
probe, 32-bit target): `Console<MinimalConfig>` = **256 B**,
`Console<FullConfig>` = **972 B** (the CI static-assert probes pin
`<= 256 B` and `<= 1024 B` respectively).

## Native `-O2` microbenchmarks (median / p99, ns per operation)

Host-side latency smoke from the CI zero-heap step (`test/bench`, GCC `-O2`;
reported every run, never gated on absolute times):

| Scenario | Median | p99 |
|---|---|---|
| feed minimal ASCII | 139 ns | 247 ns |
| feed full ASCII | 502 ns | 12,350 ns |
| feed full + Tab completion | 431 ns | 24,002 ns |
| tokenize + parse + dispatch | 485 ns | 22,578 ns |
| Bind get + validated set | 541 ns | 31,928 ns |
