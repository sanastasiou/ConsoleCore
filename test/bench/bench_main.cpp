// Reproducible zero-heap latency microbenchmarks for the ConsoleCore hot paths.
// Fixed stack arrays only (no std::string / std::vector / malloc / operator new --
// scripts/ci/native_gcc_zero_heap.sh nm-bans this object too), timed with
// std::chrono::steady_clock over several batches: each batch reports ns/op and the
// summary shows the median and p99 of those batch values, so a scheduler hiccup
// moves one sample instead of the verdict. Every timed operation must also report
// that it really did its work (bytes out, Status::Ok), or the run fails.
//
// Built and run as a fast CI smoke check (~1 s), never as a gate on absolute times:
// the numbers are logged so a Flash/CPU regression is visible in the step output.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "ConsoleCore.h"

// Declared at file scope: an explicit specialization must sit in the namespace of
// the template it specialises, so an anonymous-namespace enum would not work here.
enum class BenchMode : std::uint8_t { Idle, Auto };

template <>
struct ConsoleCore::EnumTraits<BenchMode> {
    static constexpr auto entries =
        ConsoleCore::makeEnumMap<BenchMode>({{BenchMode::Idle, "idle"}, {BenchMode::Auto, "auto"}});
};

namespace {

using namespace ConsoleCore;

constexpr std::size_t kMaxBatches{128U};
constexpr std::size_t kWarmupOps{64U};
constexpr std::size_t kSinkCap{256U};

// Anti-DCE sink: a volatile store the optimiser may neither drop nor hoist out of a loop.
volatile std::uint64_t g_sink{0U};

void doNotOptimize(std::uint64_t value) noexcept { g_sink = value; }

// Counts (and optionally captures) what the console writes. Capturing is off while
// timing, so the measured path stays a single counter update.
class Sink final : public IOutput {
public:
    void write(std::string_view data) noexcept override {
        total_ += data.size();
        if (!capturing_) {
            return;
        }
        for (const char c : data) {
            if (len_ < kSinkCap) {
                text_[len_++] = c;
            }
        }
    }

    void reset() noexcept {
        total_ = 0U;
        len_ = 0U;
    }

    [[nodiscard]] std::uint64_t bytes() const noexcept { return total_; }
    void setCapturing(bool on) noexcept { capturing_ = on; }

    [[nodiscard]] bool contains(std::string_view needle) const noexcept {
        return std::string_view{text_, len_}.find(needle) != std::string_view::npos;
    }

private:
    std::uint64_t total_{0U};
    char text_[kSinkCap]{};
    std::size_t len_{0U};
    bool capturing_{false};
};

// Never reads: the consoles are fed by hand in every scenario below.
class NoInput final : public IInput {
public:
    [[nodiscard]] std::int16_t readByte() noexcept override { return -1; }
};

// Writes an unsigned value into a fixed buffer (no printf in this TU, so the
// zero-heap nm ban has nothing to catch). Returns the digit count.
std::size_t toText(char* buffer, std::uint64_t value) noexcept {
    std::array<char, 24> digits{};
    std::size_t pos{digits.size()};
    std::uint64_t rest{value};
    bool more{true};
    while (more) {
        digits[--pos] = static_cast<char>('0' + static_cast<int>(rest % 10U));
        rest /= 10U;
        more = (rest != 0U);
    }
    const std::size_t count = digits.size() - pos;
    for (std::size_t i = 0U; i < count; ++i) {
        buffer[i] = digits[pos + i];
    }
    return count;
}

void emit(std::string_view text) noexcept {
    for (const char c : text) {
        std::fputc(c, stdout);
    }
}

void emitNumber(std::string_view label, std::uint64_t value) noexcept {
    char digits[24]{};
    const std::size_t count = toText(digits, value);
    emit(label);
    emit(std::string_view{digits, count});
}

// Times `batches` batches of `ops` operations each, prints the median / p99 of the
// per-batch ns/op, and returns false when any operation reported no work at all.
template <typename Op>
bool measure(std::string_view name, std::size_t batches, std::size_t ops, const Op& op) noexcept {
    std::array<std::uint64_t, kMaxBatches> nsPerOp{};
    bool worked = true;
    for (std::size_t i = 0U; i < kWarmupOps; ++i) {
        worked = op() && worked;
    }
    for (std::size_t batch = 0U; batch < batches; ++batch) {
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t i = 0U; i < ops; ++i) {
            worked = op() && worked;
        }
        const auto elapsed = std::chrono::steady_clock::now() - start;
        const std::uint64_t nanoseconds =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
        nsPerOp[batch] = nanoseconds / ops;
    }
    std::array<std::uint64_t, kMaxBatches> sorted = nsPerOp;
    const auto first = sorted.begin();
    const auto last = sorted.begin() + static_cast<std::ptrdiff_t>(batches);
    std::nth_element(first, first + static_cast<std::ptrdiff_t>(batches / 2U), last);
    const std::uint64_t median = sorted[batches / 2U];
    std::nth_element(first, first + static_cast<std::ptrdiff_t>((batches * 99U) / 100U), last);
    const std::uint64_t p99 = sorted[(batches * 99U) / 100U];
    emit("bench: ");
    emit(name);
    emitNumber(" | samples=", batches);
    emitNumber(" | median=", median);
    emit(" ns/op | p99=");
    emitNumber("", p99);
    emit(" ns/op\n");
    return worked;
}

// --- scenario fixtures ------------------------------------------------------

constexpr auto kRunCmd = Cmd("status", "Run", Args(), [](OutputWriter& out) { out.println("RUN_OK"); });

constexpr auto kStatusLine = std::string_view{"status\r"};

constexpr std::uint16_t kNewPort{443U};
std::uint16_t g_port{80};

constexpr auto kGateTable =
    CommandSet(Cmd("gate", "Gate at speed and address",
                   Args(Int<std::uint16_t>("rpm").range(1, 6000), Enum<BenchMode>("mode"), IPv4("addr")),
                   [](OutputWriter& out, std::uint16_t rpm, BenchMode mode, IPv4Addr addr) {
                       out.print("gate ", rpm, " ", static_cast<std::uint16_t>(mode), " ");
                       out.writeIPv4(addr);
                       out.newline();
                   }));

constexpr auto kPortTable =
    CommandSet(Bind("port", "Service port", &g_port, Int<std::uint16_t>("port").range(1, 1024)));

constexpr std::string_view kGateLine = "1500 auto 192.0.2.7";

// The VT100 sequence of scenario 3: type "abc", Left, insert 'X', Backspace, Ctrl-E,
// submit. Correct editing leaves exactly "abc" on the line, so the expected reply is
// an unknown-command error naming 'abc' -- a mangled edit names another word.
constexpr std::string_view kVtEdits[] = {
    std::string_view{"abc"},  std::string_view{"\x1b[D"}, std::string_view{"X"},
    std::string_view{"\x7f"}, std::string_view{"\x05"},   std::string_view{"\r"},
};

// One scenario: verify the expected output once with capturing on, then time the op.
template <typename Op>
bool scenario(std::string_view name, Sink& sink, const Op& op, std::string_view expected, std::size_t batches,
              std::size_t ops, int& failures) noexcept {
    sink.reset();
    sink.setCapturing(true);
    const bool verified = op();
    sink.setCapturing(false);
    const bool asExpected = verified && sink.contains(expected);
    if (!asExpected) {
        emit("bench: FAILED ");
        emit(name);
        emit(" (expected output ");
        emit(expected);
        emit(")\n");
        ++failures;
    }
    if (!measure(name, batches, ops, op)) {
        emit("bench: FAILED ");
        emit(name);
        emit(" (an operation produced no output)\n");
        ++failures;
    }
    return asExpected;
}

}  // namespace

int main() {
    int failures = 0;
    Sink sink;
    NoInput input;
    OutputWriter out{sink};

    // 1. Console<MinimalConfig>::feed -- plain ASCII bytes.
    Console<MinimalConfig> minimal{"> "};
    static_cast<void>(minimal.add(kRunCmd));
    minimal.attach(input, sink);
    const auto feedMinimal = [&sink, &minimal]() noexcept {
        sink.reset();
        for (const char c : kStatusLine) {
            minimal.feed(static_cast<std::uint8_t>(c));
        }
        return sink.bytes() > 0U;
    };
    static_cast<void>(scenario("feed_minimal_ascii", sink, feedMinimal, "RUN_OK", kMaxBatches, 256U, failures));

    // 2. Console<FullConfig>::feed -- the same plain bytes through the full editor.
    Console<FullConfig> full{"> "};
    static_cast<void>(full.add(kRunCmd));
    full.attach(input, sink);
    const auto feedFull = [&sink, &full]() noexcept {
        sink.reset();
        for (const char c : kStatusLine) {
            full.feed(static_cast<std::uint8_t>(c));
        }
        return sink.bytes() > 0U;
    };
    static_cast<void>(scenario("feed_full_ascii", sink, feedFull, "RUN_OK", kMaxBatches, 256U, failures));

    // 3. Console<FullConfig>::feed -- VT100 cursor editing.
    Console<FullConfig> editor{"> "};
    static_cast<void>(editor.add(kRunCmd));
    editor.attach(input, sink);
    const auto feedVt = [&sink, &editor]() noexcept {
        sink.reset();
        for (const std::string_view part : kVtEdits) {
            for (const char c : part) {
                editor.feed(static_cast<std::uint8_t>(c));
            }
        }
        return sink.bytes() > 0U;
    };
    static_cast<void>(
        scenario("feed_full_vt100_edit", sink, feedVt, "unknown command 'abc'", kMaxBatches, 128U, failures));

    // 4. Console<FullConfig>::feed -- Tab completion ("st" + Tab, submitted).
    Console<FullConfig> tabbed{"> "};
    static_cast<void>(tabbed.add(kRunCmd));
    tabbed.attach(input, sink);
    const auto feedTab = [&sink, &tabbed]() noexcept {
        sink.reset();
        for (const char c : std::string_view{"st\t\r"}) {
            tabbed.feed(static_cast<std::uint8_t>(c));
        }
        return sink.bytes() > 0U;
    };
    static_cast<void>(scenario("feed_full_tab_complete", sink, feedTab, "RUN_OK", kMaxBatches, 128U, failures));

    // 5. tokenize + typed parsing/validation + CommandTable::dispatch.
    CommandLine<8> cmdline;
    const auto tokenizeParseDispatch = [&sink, &out, &cmdline]() noexcept {
        sink.reset();
        const bool tokenized = (cmdline.tokenize(kGateLine) == TokenizeError::Ok) && (cmdline.size() == 3U);
        const bool parsed = Int<std::uint16_t>("rpm").parse(cmdline.token(0)).has_value() &&
                            Enum<BenchMode>("mode").parse(cmdline.token(1)).has_value() &&
                            IPv4("addr").parse(cmdline.token(2)).has_value();
        const bool dispatched = kGateTable.dispatch("gate 1500 auto 192.0.2.7", out) == Status::Ok;
        return tokenized && parsed && dispatched && (sink.bytes() > 0U);
    };
    static_cast<void>(
        scenario("tokenize_parse_dispatch", sink, tokenizeParseDispatch, "192.0.2.7", kMaxBatches, 128U, failures));

    // 6. Bind() get and validated set.
    const auto bindGetSet = [&sink, &out]() noexcept {
        sink.reset();
        const bool got = kPortTable.dispatch("port", out) == Status::Ok;
        const bool set = kPortTable.dispatch("port 443", out) == Status::Ok;
        const bool refused = kPortTable.dispatch("port 9999", out) != Status::Ok;
        return got && set && refused && (g_port == kNewPort) && (sink.bytes() > 0U);
    };
    static_cast<void>(
        scenario("bind_get_and_validated_set", sink, bindGetSet, "port = 443", kMaxBatches, 128U, failures));

    doNotOptimize(sink.bytes());
    static_cast<void>(std::fputs(
        failures == 0 ? "bench: all scenarios produced their expected output\n" : "bench: FAILED scenario(s)\n",
        stdout));
    return failures;
}
