// fuzz_parsers_validators: feeds the fuzzer's byte stream, as a string_view, into
// the tokenizer/unescape path, every parser (all integer types x every base, float
// finite/non-finite, bool flex/strict, enum CI/CS, IPv4, MAC, hex bytes) and every
// validator. When a validator accepts a token it must satisfy the validator's own
// bounds; when a parser accepts it must not crash, read out of bounds or trip UB.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "ConsoleCore.h"

using namespace ConsoleCore;

namespace {

[[noreturn]] void fail(const char* what) noexcept {
    std::fprintf(stderr, "fuzz-assert: %s\n", what);
    __builtin_trap();
}

// A fuzz-local enum with a traits map, for the Enum validator and parseEnum. The
// specialization must precede every parseEnum<E> use in this TU.
enum class FuzzLevel : std::uint8_t { Debug, Info, Warn, Error };

}  // namespace

template <>
struct ConsoleCore::EnumTraits<FuzzLevel> {
    static constexpr auto entries = makeEnumMap<FuzzLevel>({{FuzzLevel::Debug, "debug"},
                                                            {FuzzLevel::Info, "info"},
                                                            {FuzzLevel::Warn, "warn"},
                                                            {FuzzLevel::Error, "error"}});
};

namespace {

// Custom-arg parse fn: exactly 1..4 ASCII digits, for the Custom validator path.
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

// Bound validators: built once, const methods, no mutable state across inputs.
constexpr auto kIntStep = Int<int>("i").range(-100, 100).step(5);
constexpr auto kIntOneOf = Int<std::uint8_t>("i").oneOf(1, 5, 9);
constexpr auto kIntU64 = Int<std::uint64_t>("i").range(0U, 1000U);
constexpr auto kFloatRange = Float<double>("f").range(0.0, 10.0);
constexpr auto kFloatNf = Float<double>("f").allowNonFinite();
constexpr auto kBoolStrict = Bool("b").strict();
constexpr auto kStrLen = Str("s").len(2, 8);
constexpr auto kStrHex = Str("s").charset(Charset::Hex);
constexpr auto kEnumCs = Enum<FuzzLevel>("e").caseSensitive();
constexpr auto kHex = HexBytes<32>("h").len(1, 4);

// Exercises the whole raw parser surface for crash/UB (not bounds) coverage.
void feedParsers(std::string_view sv) noexcept {
    static_cast<void>(parseInt<std::int8_t>(sv, IntBase::Dec));
    static_cast<void>(parseInt<std::uint8_t>(sv, IntBase::Hex));
    static_cast<void>(parseInt<std::int16_t>(sv, IntBase::Bin));
    static_cast<void>(parseInt<std::uint16_t>(sv, IntBase::Auto));
    static_cast<void>(parseInt<std::int32_t>(sv, IntBase::Dec));
    static_cast<void>(parseInt<std::uint32_t>(sv, IntBase::Hex));
    static_cast<void>(parseInt<std::int64_t>(sv, IntBase::Auto));
    static_cast<void>(parseInt<std::uint64_t>(sv, IntBase::Dec));
    static_cast<void>(parseFloat<float>(sv, false));
    static_cast<void>(parseFloat<double>(sv, true));
    static_cast<void>(parseBool(sv, false));
    static_cast<void>(parseBool(sv, true));
    static_cast<void>(parseEnum<FuzzLevel>(sv, false));
    static_cast<void>(parseEnum<FuzzLevel>(sv, true));
    static_cast<void>(parseIPv4(sv));
    static_cast<void>(parseMac(sv));
    static_cast<void>(parseHexBytes<32>(sv));
}

// The tokenizer + unescape path, with the documented token/scratch invariants.
void feedTokenizer(std::string_view sv) noexcept {
    CommandLine<FullConfig.maxTokens> cl;
    const TokenizeError err = cl.tokenize(sv);
    if (cl.size() > FullConfig.maxTokens) {
        fail("token-count");
    }
    // tokenizeLine's exact postcondition on each error (CommandLine.cpp:57-74): the
    // capacity check `count == out.size()` runs before the quote scan, so
    // TooManyTokens is returned only with the buffer exactly full, while
    // UnterminatedQuote is returned only while the buffer still had room. Each
    // branch is therefore a falsifiable bound on cl.size(), not an inert (void)err.
    if (err == TokenizeError::TooManyTokens) {
        if (cl.size() != FullConfig.maxTokens) {
            fail("too-many-tokens-count");
        }
    } else if (err == TokenizeError::UnterminatedQuote) {
        if (cl.size() >= FullConfig.maxTokens) {
            fail("unterminated-quote-count");
        }
    }
    std::array<char, FullConfig.maxLineLength> scratch{};
    for (const Token& tok : cl.tokens()) {
        const std::optional<std::string_view> un = unescapeToken(tok, scratch);
        // An escape-free token is returned verbatim as a view into the line (it may
        // be longer than scratch); only an escaped token is unescaped into scratch,
        // so that is the only result bounded by scratch.size() (CommandLine.cpp:88).
        if (un.has_value() && tok.escaped && (un->size() > scratch.size())) {
            fail("unescape-fit");
        }
    }
}

// Every validator: an accepted token must satisfy the validator's own bounds.
void feedValidators(std::string_view sv) noexcept {
    if (const auto v = kIntStep.parse(sv); v.has_value()) {
        const int x = *v;
        if (!((x >= -100) && (x <= 100) && (((x + 100) % 5) == 0))) {
            fail("int-step");
        }
    }
    if (const auto v = kIntOneOf.parse(sv); v.has_value()) {
        if (!((*v == 1U) || (*v == 5U) || (*v == 9U))) {
            fail("int-oneof");
        }
    }
    if (const auto v = kIntU64.parse(sv); v.has_value()) {
        if (!((*v >= 0U) && (*v <= 1000U))) {
            fail("int-u64-range");
        }
    }
    if (const auto v = kFloatRange.parse(sv); v.has_value()) {
        if (!((*v >= 0.0) && (*v <= 10.0))) {
            fail("float-range");
        }
    }
    static_cast<void>(kFloatNf.parse(sv));
    static_cast<void>(kBoolStrict.parse(sv));
    if (const auto v = kStrLen.parse(sv); v.has_value()) {
        if (!(v->size() >= 2U && v->size() <= 8U)) {
            fail("str-len");
        }
    }
    if (const auto v = kStrHex.parse(sv); v.has_value()) {
        for (const char c : *v) {
            const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            if (!hex) {
                fail("str-hex-charset");
            }
        }
    }
    static_cast<void>(IPv4("ip").parse(sv));
    static_cast<void>(MacAddr("m").parse(sv));
    if (const auto v = kHex.parse(sv); v.has_value()) {
        if (!((v->size >= 1U) && (v->size <= 4U))) {
            fail("hexbytes-len");
        }
    }
    if (const auto v = kEnumCs.parse(sv); v.has_value()) {
        if (!EnumArg<FuzzLevel>::accepts(*v)) {
            fail("enum-cs");
        }
    }
    static_cast<void>(Custom<std::uint16_t>("ch", &parseChannel, &channelOk, "1..1000").parse(sv));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view sv{reinterpret_cast<const char*>(data), size};
    feedTokenizer(sv);
    feedParsers(sv);
    feedValidators(sv);
    return 0;
}
