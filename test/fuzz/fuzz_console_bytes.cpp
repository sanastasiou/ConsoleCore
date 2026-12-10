// fuzz_console_bytes: drives a fresh Console<FullConfig> and a fresh
// Console<MinimalConfig> (both wired to a rich command tree and a bounded stack
// capture sink) with the fuzzer's raw byte stream, then asserts the documented
// editor/history bounds and that a Minimal console never emits an ANSI escape byte.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "ConsoleCore.h"

using namespace ConsoleCore;

namespace {

[[noreturn]] void fail(const char* /*what*/) noexcept { __builtin_trap(); }

// A fuzz-local enum for the Enum argument type in the mixed command.
enum class CLvl : std::uint8_t { Quiet, Loud };

}  // namespace

template <>
struct ConsoleCore::EnumTraits<CLvl> {
    static constexpr auto entries = makeEnumMap<CLvl>({{CLvl::Quiet, "quiet"}, {CLvl::Loud, "loud"}});
};

namespace {

[[nodiscard]] std::optional<std::uint16_t> parseChannel(std::string_view text) noexcept {
    if (text.empty() || (text.size() > 4U)) {
        return std::nullopt;
    }
    std::uint32_t acc = 0U;
    for (const char c : text) {
        if ((c < '0') || (c > '9')) {
            return std::nullopt;
        }
        acc = acc * 10U + static_cast<std::uint32_t>(c - '0');
    }
    return static_cast<std::uint16_t>(acc);
}
[[nodiscard]] bool channelOk(const std::uint16_t& v) noexcept { return (v >= 1U) && (v <= 1000U); }
void channelCompleter(std::string_view prefix, CompletionSink emit) noexcept {
    for (const std::string_view cand :
         {std::string_view("1"), std::string_view("10"), std::string_view("100"), std::string_view("1000")}) {
        if ((cand.size() >= prefix.size()) && std::equal(prefix.begin(), prefix.end(), cand.begin())) {
            emit(cand);
        }
    }
}

// Bounded, stack-owned output sink. Records how much was written (dropping the
// overflow past the buffer) but flags any 0x1B seen anywhere, so truncation can
// never hide an escape byte.
struct BoundedSink final : IOutput {
    static constexpr std::size_t kCap = 65536U;
    std::array<char, kCap> buf{};
    std::size_t len{0U};
    bool sawEsc{false};

    void consume(char c) noexcept {
        if (static_cast<std::uint8_t>(c) == 0x1BU) {
            sawEsc = true;
        }
        if (len < buf.size()) {
            buf[len++] = c;
        }
    }
    void write(std::string_view data) noexcept override {
        for (const char c : data) {
            consume(c);
        }
    }
    void putChar(char c) noexcept override { consume(c); }
    void flush() noexcept override {}
};

struct Device {
    std::uint16_t port{80U};
    std::int32_t rpm{0};
    void setRpm(std::int32_t value) noexcept { rpm = value; }
};

constexpr auto kTree = CommandSet(
    Cmd("status", "Show status", Args(), [](OutputWriter& o) { o.println("status ok"); }),
    Cmd("mix", "Mix",
        Args(Int<int>("i"), Float<double>("f"), Bool("b"), Str("s"), IPv4("ip"), MacAddr("mac"), HexBytes<32>("h"),
             Enum<CLvl>("lvl")),
        [](OutputWriter& o, int i, double f, bool b, std::string_view s, IPv4Addr ip, MacAddress mac, FixedBytes<32> h,
           CLvl lvl) {
            o.println("mix ", i, " ", f, " ", b, " ", s, " ", ip, " ", mac, " ", h.size, " ", static_cast<int>(lvl));
        }),
    Cmd("cfg", "Cfg",
        Args(Int<std::uint16_t>("ch").range(1, 1000), Opt(Int<std::uint8_t>("g")).defaulted(7), Variadic("rest")),
        [](OutputWriter& o, std::uint16_t ch, std::uint8_t g, std::span<const std::string_view> rest) {
            o.println("cfg ", ch, " ", g, " ", rest.size());
        }),
    Cmd("ch", "Channel",
        Args(Custom<std::uint16_t>("ch", &parseChannel, &channelOk, "1..1000").completer(&channelCompleter)),
        [](OutputWriter& o, std::uint16_t c) { o.println("ch ", c); }));

constexpr auto kDev =
    Group("dev", "Device", Bind("port", "TCP port", &Device::port, Int<std::uint16_t>("port").range(1, 65535)),
          Cmd("rpm", "Set rpm", Args(Int<std::int32_t>("rpm").range(-6000, 6000)), &Device::setRpm));

template <ConsoleConfig Cfg>
void checkEditorBounds(Console<Cfg>& console, const char* what) noexcept {
    const std::size_t len = console.editor().line().size();
    if (len > Cfg.maxLineLength) {
        fail(what);
    }
    if (console.editor().cursor() > len) {
        fail(what);
    }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    BoundedSink fullSink;
    BoundedSink minSink;
    Device devFull;
    Device devMin;

    Console<FullConfig> full;
    full.setOutput(fullSink);
    // Positive controls: a silently-failed add() or a printPrompt() that wrote
    // nothing would otherwise let every later bound check pass vacuously.
    if (!full.add(kTree)) {
        fail("add-tree-full");
    }
    if (!full.add(kDev, devFull)) {
        fail("add-dev-full");
    }
    full.printPrompt();
    if (fullSink.len == 0U) {
        fail("full-prompt-empty");
    }

    Console<MinimalConfig> minimal;
    minimal.setOutput(minSink);
    if (!minimal.add(kTree)) {
        fail("add-tree-min");
    }
    if (!minimal.add(kDev, devMin)) {
        fail("add-dev-min");
    }
    minimal.printPrompt();
    if (minSink.len == 0U) {
        fail("min-prompt-empty");
    }
    // MinimalConfig has ANSI color off, so even the prompt must carry no escape byte.
    if (minSink.sawEsc) {
        fail("min-prompt-esc");
    }

    for (std::size_t i = 0U; i < size; ++i) {
        full.feed(data[i]);
        minimal.feed(data[i]);
    }

    // Editor bounds (both configs).
    checkEditorBounds(full, "editor-full");
    checkEditorBounds(minimal, "editor-min");

    // History bounds (FullConfig only; Minimal has no history).
    if (full.history().count() > FullConfig.historyMaxEntries) {
        fail("hist-count");
    }
    if (full.history().usedBytes() > FullConfig.historyBytes) {
        fail("hist-bytes");
    }

    // The Minimal console emits only printable echo, CR/LF, backspace and prompt
    // text: never an ANSI escape byte, for any input.
    if (minSink.sawEsc) {
        fail("minimal-esc");
    }
    return 0;
}
