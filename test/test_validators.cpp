#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

#include "ConsoleCore/Validators.h"
#include "test_harness.h"

using namespace ConsoleCore;

namespace {

enum class Speed : std::uint8_t { Slow, Fast };

// Collects completion candidates as "a,b,c".
class Candidates {
public:
    void operator()(std::string_view candidate) const noexcept {
        out_.write(candidate);
        out_.write(",");
    }
    [[nodiscard]] std::string_view text() const noexcept { return out_.text(); }

private:
    mutable harness::RecordingOutput out_;
};

template <typename V>
std::string_view completions(const V& validator, std::string_view prefix, Candidates& sink) {
    detail::completeWith(validator, prefix, CompletionSink{sink});
    return sink.text();
}

template <typename V>
std::string_view hint(const V& validator, harness::RecordingOutput& sink) {
    OutputWriter out{sink, false};
    validator.writeHint(out);
    return sink.text();
}

bool noDigits(char c) noexcept { return (c < '0') || (c > '9'); }

std::optional<std::uint8_t> parsePercent(std::string_view text) noexcept {
    if (text.empty() || (text.back() != '%')) {
        return std::nullopt;
    }
    return parseInt<std::uint8_t>(text.substr(0U, text.size() - 1U));
}

bool atMostHundred(const std::uint8_t& value) noexcept { return value <= 100U; }

void percentChoices(std::string_view prefix, CompletionSink emit) noexcept {
    detail::emitIfPrefix("50%", prefix, true, emit);
}

}  // namespace

template <>
struct ConsoleCore::EnumTraits<Speed> {
    static constexpr auto entries = makeEnumMap<Speed>({{Speed::Slow, "slow"}, {Speed::Fast, "Fast"}});
};

TEST_CASE(int_rules_range_step_and_one_of) {
    constexpr auto port = Int<std::uint16_t>("port").range(1, 65535);
    CHECK(port.parse("443") == std::uint16_t{443});
    CHECK(!port.parse("0"));
    CHECK(!port.parse("65536"));
    CHECK(!port.parse("x"));

    constexpr auto rpm = Int<std::int32_t>("rpm").range(-6000, 6000).step(50);
    CHECK(rpm.parse("-5950") == -5950);
    CHECK(!rpm.parse("-5949"));
    CHECK(!rpm.parse("6001"));
    CHECK(rpm.accepts(6000));

    constexpr auto even = Int<std::int8_t>("even").step(2);
    CHECK(even.accepts(-4));
    CHECK(!even.accepts(-3));
    CHECK(even.accepts(6));
    constexpr auto evenUnsigned = Int<std::uint8_t>("evenu").step(2);
    CHECK(evenUnsigned.accepts(4U));
    CHECK(!evenUnsigned.accepts(5U));

    constexpr auto pin = Int<std::uint8_t>("pin").oneOf(2, 4, 5, 18);
    CHECK(pin.parse("18") == std::uint8_t{18});
    CHECK(!pin.parse("3"));
    CHECK(!pin.parse("x"));

    constexpr auto hex = Int<std::uint8_t>("reg").base(IntBase::Hex);
    CHECK(hex.parse("ff") == std::uint8_t{255});
    CHECK(Int<std::uint8_t>("n").parse("010") == std::uint8_t{10});
    CHECK(!Int<std::uint8_t>("n").range(1, 9).parse("0"));
    CHECK(!Int<std::uint8_t>("n").parse("x"));
}

TEST_CASE(int_step_origin_and_range_bounds_are_separate_checks) {
    // A step with no range is measured from 0. For a signed type that is the biased
    // key 2^63, so only a step that does not divide it can tell the origin apart (review #812).
    constexpr auto delta = Int<std::int32_t>("delta").step(3);
    for (const std::string_view text : std::array<std::string_view, 5U>{"-6", "-3", "0", "3", "6"}) {
        CHECK(delta.parse(text).has_value());
    }
    for (const std::string_view text : std::array<std::string_view, 6U>{"-4", "-2", "-1", "1", "2", "4"}) {
        CHECK(!delta.parse(text));
    }

    // The range bounds are checked on their own: neither may hide behind the step check.
    constexpr auto bounded = Int<std::uint16_t>("v").range(10U, 20U);
    CHECK(bounded.parse("20") == std::uint16_t{20});
    CHECK(!bounded.parse("21"));

    constexpr auto stepped = Int<std::uint16_t>("s").range(10U, 20U).step(2U);
    CHECK(stepped.parse("10") == std::uint16_t{10});
    CHECK(stepped.parse("20") == std::uint16_t{20});
    CHECK(!stepped.parse("22"));  // a step(2) multiple of 10, above the range
    CHECK(!stepped.parse("8"));   // a step(2) multiple of 10, below the range

    // A range minimum that is not a step multiple anchors the ladder at the minimum, not at
    // zero (review #889 F1): anchoring at zero would reject the true first step 1 and accept
    // the zero-anchored multiples 3, 6 and 9.
    constexpr auto odd = Int<std::uint16_t>("odd").range(1U, 10U).step(3U);
    for (const std::string_view text : std::array<std::string_view, 4U>{"1", "4", "7", "10"}) {
        CHECK(odd.parse(text).has_value());
    }
    for (const std::string_view text : std::array<std::string_view, 7U>{"0", "2", "3", "5", "6", "9", "11"}) {
        CHECK(!odd.parse(text));
    }
}

// Every outcome of one validator's parse: rejected text, rejected by its rules, accepted.
template <typename V>
void checkParsePaths(const V& validator, std::string_view rejectedByRule, std::string_view accepted) {
    CHECK(!validator.parse("zz"));
    CHECK(!validator.parse(rejectedByRule));
    CHECK(validator.parse(accepted).has_value());
}

TEST_CASE(int_hints_and_completions_use_the_parse_radix) {
    constexpr auto reg = Int<std::uint8_t>("reg").base(IntBase::Hex).oneOf(0x10, 0xA5);
    harness::RecordingOutput hexHint;
    CHECK(hint(reg, hexHint) == "0x10|0xA5");
    Candidates hexCandidates;
    CHECK(completions(reg, "0xa", hexCandidates) == "0xA5,");
    CHECK(reg.parse("0xA5") == std::uint8_t{0xA5});  // every advertised candidate round-trips
    CHECK(reg.parse("0x10") == std::uint8_t{0x10});
    checkParsePaths(reg, "0x11", "0xa5");

    constexpr auto mask = Int<std::int8_t>("mask").base(IntBase::Bin).oneOf(-5, 3);
    harness::RecordingOutput binHint;
    CHECK(hint(mask, binHint) == "-0b101|0b11");
    Candidates binCandidates;
    CHECK(completions(mask, "-0B", binCandidates) == "-0b101,");
    CHECK(mask.parse("-0b101") == std::int8_t{-5});
    CHECK(mask.parse("0b11") == std::int8_t{3});
    checkParsePaths(mask, "0b1", "0B11");

    harness::RecordingOutput hexRange;
    CHECK(hint(Int<std::int16_t>("h").base(IntBase::Hex).range(-16, 255), hexRange) == "int -0x10..0xFF");
    harness::RecordingOutput decimal;
    CHECK(hint(Int<std::uint8_t>("d").base(IntBase::Dec).oneOf(7), decimal) == "7");
}

TEST_CASE(int_hint_and_completion) {
    harness::RecordingOutput plain;
    CHECK(hint(Int<std::int64_t>("n"), plain) == "int");
    harness::RecordingOutput ranged;
    CHECK(hint(Int<std::int32_t>("rpm").range(-6000, 6000).step(50), ranged) == "int -6000..6000 step 50");
    harness::RecordingOutput choices;
    CHECK(hint(Int<std::int16_t>("lvl").oneOf(-1, 0, 10), choices) == "-1|0|10");

    Candidates all;
    CHECK(completions(Int<std::int16_t>("lvl").oneOf(-1, 10, 12), "1", all) == "10,12,");
    Candidates none;
    CHECK(completions(Int<std::uint16_t>("port"), "", none).empty());
}

TEST_CASE(int_oneof_stays_consistent_with_range_and_step) {
    // Every oneOf value also satisfies range/step, so the hint, the Tab candidates
    // and parse() all agree on exactly that set (review #785).
    constexpr auto v = Int<std::uint8_t>("x").range(3U, 10U).step(2U).oneOf(3U, 5U, 7U);
    harness::RecordingOutput hintText;
    CHECK(hint(v, hintText) == "3|5|7");
    Candidates choices;
    CHECK(completions(v, "", choices) == "3,5,7,");
    CHECK(v.parse("3") == std::uint8_t{3});
    CHECK(v.parse("5") == std::uint8_t{5});
    CHECK(v.parse("7") == std::uint8_t{7});
    CHECK(!v.parse("4"));
    CHECK(!v.parse("9"));
    CHECK(!v.parse("2"));
    CHECK(!v.parse("11"));
    CHECK(!v.parse("x"));  // non-numeric: exercises parse()'s parse-failure branch for this instantiation
}

TEST_CASE(float_rules_and_hint) {
    constexpr auto ratio = Float<float>("ratio").range(0.0F, 1.0F);
    CHECK(ratio.parse("0.5") == 0.5F);
    CHECK(!ratio.parse("1.5"));
    CHECK(!ratio.parse("-0.5"));
    CHECK(!Float<double>("x").accepts(std::numeric_limits<double>::quiet_NaN()));
    CHECK(Float<double>("x").allowNonFinite().accepts(std::numeric_limits<double>::quiet_NaN()));
    CHECK(!ratio.parse("abc"));
    CHECK(!Float<double>("x").parse("inf"));
    CHECK(!Float<double>("x").accepts(std::numeric_limits<double>::infinity()));
    CHECK(!Float<double>("x").accepts(-std::numeric_limits<double>::infinity()));
    CHECK(Float<double>("x").allowNonFinite().parse("-inf").has_value());
    CHECK(!Float<double>("x").range(0.0, 1.0).parse("2"));

    // Range bounds are inclusive on both ends (review #889 F2): '>' for '>=' or '<' for '<='
    // drops exactly the endpoint values, while the just-outside values already fail the true bounds.
    constexpr auto temp = Float<double>("f").range(-1.5, 2.5);
    CHECK(temp.parse("-1.5") == -1.5);
    CHECK(temp.parse("2.5") == 2.5);
    CHECK(!temp.parse("-1.51"));
    CHECK(!temp.parse("2.51"));

    harness::RecordingOutput plain;
    CHECK(hint(Float<double>("x"), plain) == "float");
    harness::RecordingOutput ranged;
    CHECK(hint(ratio, ranged) == "float 0.000..1.000");
}

TEST_CASE(bool_flexible_strict_hint_and_completion) {
    CHECK(Bool("on").parse("ENABLE") == true);
    CHECK(Bool("on").parse("off") == false);
    CHECK(!Bool("on").strict().parse("yes"));
    CHECK(Bool("on").strict().parse("true") == true);

    harness::RecordingOutput flexible;
    CHECK(hint(Bool("on"), flexible) == "bool");
    harness::RecordingOutput strict;
    CHECK(hint(Bool("on").strict(), strict) == "true|false");

    Candidates all;
    CHECK(completions(Bool("on"), "", all) == "true,false,");
    Candidates upper;
    CHECK(completions(Bool("on"), "F", upper) == "false,");
    Candidates longer;
    CHECK(completions(Bool("on"), "falsey", longer).empty());
    // A prefix equal to a candidate still matches it (review #812).
    Candidates same;
    CHECK(completions(Bool("flag"), "true", same) == "true,");
    Candidates sameFalse;
    CHECK(completions(Bool("flag"), "false", sameFalse) == "false,");
}

TEST_CASE(str_length_charset_predicate_and_hint) {
    constexpr auto host = Str("host").len(1, 8).charset(Charset::Hostname);
    CHECK(host.parse("esp-32.l") == std::string_view{"esp-32.l"});
    CHECK(!host.parse(""));
    CHECK(!host.parse("esp32-node"));
    CHECK(!host.parse("a_b"));
    CHECK(host.maxLen() == 8U);

    constexpr auto word = Str("word").predicate(&noDigits);
    CHECK(word.parse("abc").has_value());
    CHECK(!word.parse("a1"));
    CHECK(Str("any").parse("x y").has_value());

    CHECK(Str("s").charset(Charset::Alnum).accepts("aZ9"));
    CHECK(!Str("s").charset(Charset::Alnum).accepts("-"));
    for (const char outside : std::string_view{"/:@[`{"}) {
        CHECK(!Str("s").charset(Charset::Alnum).accepts(std::string_view{&outside, 1U}));
        CHECK(!Str("s").charset(Charset::Hex).accepts(std::string_view{&outside, 1U}));
    }
    CHECK(Str("s").charset(Charset::Hex).accepts("09afAF"));
    CHECK(!Str("s").charset(Charset::Hex).accepts("g"));
    CHECK(!Str("s").charset(Charset::Hex).accepts("G"));
    CHECK(Str("s").charset(Charset::Identifier).accepts("a_1"));
    CHECK(!Str("s").charset(Charset::Identifier).accepts("a-1"));
    CHECK(Str("s").charset(Charset::Printable).accepts(" ~"));
    CHECK(!Str("s").charset(Charset::Printable).accepts("\t"));
    CHECK(!Str("s").charset(Charset::Printable).accepts("\x7F"));
    CHECK(Str("s").charset(Charset::Ascii).accepts("\x7F"));
    CHECK(!Str("s").charset(Charset::Ascii).accepts("\xC3\xA9"));

    harness::RecordingOutput plain;
    CHECK(hint(Str("s"), plain) == "str");
    harness::RecordingOutput full;
    CHECK(hint(host, full) == "str 1..8 hostname");
    harness::RecordingOutput capped;
    CHECK(hint(Str("s").len(0, 4), capped) == "str 0..4");
}

TEST_CASE(enum_accepts_only_mapped_values) {
    CHECK(EnumArg<Speed>::accepts(Speed::Fast));
    CHECK(!EnumArg<Speed>::accepts(static_cast<Speed>(9U)));
    constexpr auto speed = Opt(Enum<Speed>("speed")).defaulted(Speed::Slow);
    CHECK(speed.take({}, 0U) == Speed::Slow);
    const std::array<std::string_view, 1U> given{"FAST"};
    CHECK(speed.take(given, 0U) == Speed::Fast);
}

TEST_CASE(enum_case_rules_hint_and_completion) {
    constexpr auto speed = Enum<Speed>("speed");
    CHECK(speed.parse("FAST") == Speed::Fast);
    CHECK(!speed.caseSensitive().parse("fast"));
    CHECK(speed.caseSensitive().parse("Fast") == Speed::Fast);

    harness::RecordingOutput options;
    CHECK(hint(speed, options) == "slow|Fast");

    Candidates folded;
    CHECK(completions(speed, "f", folded) == "Fast,");
    Candidates exact;
    CHECK(completions(speed.caseSensitive(), "f", exact).empty());
}

TEST_CASE(network_validators) {
    CHECK(IPv4("ip").parse("10.0.0.1") == IPv4Addr{{10U, 0U, 0U, 1U}});
    CHECK(!IPv4("ip").parse("10.0.0"));
    CHECK(MacAddr("mac").parse("AA:BB:CC:DD:EE:FF").has_value());
    CHECK(!MacAddr("mac").parse("AA:BB"));

    harness::RecordingOutput ip;
    CHECK(hint(IPv4("ip"), ip) == "ipv4");
    harness::RecordingOutput mac;
    CHECK(hint(MacAddr("mac"), mac) == "mac");

    Candidates none;
    CHECK(completions(IPv4("ip"), "", none).empty());
}

TEST_CASE(hex_bytes_length_rules) {
    constexpr auto data = HexBytes<4U>("data").len(2, 3);
    CHECK(data.parse("0102")->size == 2U);
    CHECK(!data.parse("01"));
    CHECK(!data.parse("01020304"));
    CHECK(!data.parse("zz"));

    harness::RecordingOutput ranged;
    CHECK(hint(data, ranged) == "hex 2..3");
    harness::RecordingOutput full;
    CHECK(hint(HexBytes<4U>("data"), full) == "hex 0..4");
}

TEST_CASE(custom_parse_validate_hint_and_completer) {
    constexpr auto duty = Custom<std::uint8_t>("duty", &parsePercent, &atMostHundred, "0..100%");
    CHECK(duty.parse("40%") == std::uint8_t{40});
    CHECK(!duty.parse("40"));
    CHECK(!duty.parse("140%"));
    CHECK(Custom<std::uint8_t>("any", &parsePercent, nullptr, "n%").parse("140%").has_value());

    harness::RecordingOutput text;
    CHECK(hint(duty, text) == "0..100%");

    Candidates none;
    CHECK(completions(duty, "", none).empty());
    Candidates some;
    CHECK(completions(duty.completer(&percentChoices), "5", some) == "50%,");
}

TEST_CASE(optional_and_defaulted_arguments) {
    const std::array<std::string_view, 2U> words{"7", "x"};
    const std::span<const std::string_view> view{words};

    constexpr auto level = Opt(Int<std::uint8_t>("level").range(1, 9));
    CHECK(level.name() == "level");
    CHECK(level.take(view, 0U) == std::optional<std::uint8_t>{7U});
    CHECK(!level.take(view, 1U).has_value());
    const auto absent = level.take(view, 2U);
    CHECK(absent.has_value() && !absent->has_value());

    constexpr auto mask = Opt(Int<std::uint8_t>("mask").range(1, 9)).defaulted(3);
    CHECK(mask.name() == "mask");
    CHECK(mask.take(view, 0U) == std::uint8_t{7U});
    CHECK(mask.take(view, 2U) == std::uint8_t{3U});
    CHECK(!mask.take(view, 1U).has_value());
    CHECK(Opt(IPv4("gw")).defaulted(IPv4Addr{{1U, 2U, 3U, 4U}}).take(view, 5U) == IPv4Addr{{1U, 2U, 3U, 4U}});

    harness::RecordingOutput optHint;
    CHECK(hint(level, optHint) == "int 1..9");
    harness::RecordingOutput defHint;
    CHECK(hint(mask, defHint) == "int 1..9");

    Candidates optDone;
    CHECK(completions(Opt(Bool("b")), "t", optDone) == "true,");
    Candidates defDone;
    CHECK(completions(Opt(Bool("b")).defaulted(true), "f", defDone) == "false,");
}

TEST_CASE(variadic_takes_the_rest) {
    const std::array<std::string_view, 3U> words{"a", "b", "c"};
    constexpr auto rest = Variadic("rest").minCount(1).maxCount(2);
    CHECK(rest.minimum() == 1U);
    CHECK(rest.maximum() == 2U);
    CHECK(rest.take(words, 1U)->size() == 2U);
    CHECK(rest.take(words, 3U)->empty());
    CHECK(rest.take(words, 5U)->empty());  // past the end: preceding Opt(...) omitted
    CHECK(Variadic("all").maximum() == std::numeric_limits<std::size_t>::max());

    harness::RecordingOutput text;
    CHECK(hint(rest, text) == "str");
}
