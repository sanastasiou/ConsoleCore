#include "Parsers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace ConsoleCore {

namespace {

constexpr std::uint8_t kInvalidDigit{0xFFU};
constexpr std::uint8_t kDecimalRadix{10U};
constexpr std::uint8_t kHexRadix{16U};
constexpr std::uint8_t kBinaryRadix{2U};
constexpr std::uint8_t kLetterDigitOffset{10U};
constexpr std::uint64_t kMantissaLimit{1000000000000000000U};
constexpr std::int32_t kExponentCap{100000};
constexpr std::int32_t kExponentClamp{400};
constexpr std::int32_t kMaxPowerStep{300};  // 10^300 is finite; 10^309 overflows to +inf
constexpr double kTen{10.0};
constexpr std::uint64_t kByteMax{0xFFU};
constexpr std::size_t kHexPairLength{2U};
constexpr std::size_t kSeparatedStride{3U};
constexpr std::size_t kMacTextLength{17U};
constexpr std::size_t kMacSeparatorIndex{2U};
constexpr std::size_t kIPv4Octets{4U};
constexpr detail::IntegerLimits kByteLimits{.positiveMax = kByteMax, .negativeMax = 0U};

struct BoolWord {
    std::string_view word;
    bool value{false};
    bool strictAllowed{false};
};

constexpr std::array<BoolWord, 10U> kBoolWords{{
    {.word = "true", .value = true, .strictAllowed = true},
    {.word = "false", .value = false, .strictAllowed = true},
    {.word = "1", .value = true, .strictAllowed = false},
    {.word = "0", .value = false, .strictAllowed = false},
    {.word = "yes", .value = true, .strictAllowed = false},
    {.word = "no", .value = false, .strictAllowed = false},
    {.word = "on", .value = true, .strictAllowed = false},
    {.word = "off", .value = false, .strictAllowed = false},
    {.word = "enable", .value = true, .strictAllowed = false},
    {.word = "disable", .value = false, .strictAllowed = false},
}};

[[nodiscard]] char toLowerAscii(char c) noexcept {
    return ((c >= 'A') && (c <= 'Z')) ? static_cast<char>((c - 'A') + 'a') : c;
}

[[nodiscard]] bool isDecimalDigit(char c) noexcept { return (c >= '0') && (c <= '9'); }

[[nodiscard]] std::uint8_t digitValue(char c) noexcept {
    if (isDecimalDigit(c)) {
        return static_cast<std::uint8_t>(c - '0');
    }
    const char lower = toLowerAscii(c);
    if ((lower >= 'a') && (lower <= 'f')) {
        return static_cast<std::uint8_t>((lower - 'a') + kLetterDigitOffset);
    }
    return kInvalidDigit;
}

[[nodiscard]] bool stripPrefixIgnoreCase(std::string_view& text, std::string_view prefix) noexcept {
    const bool present =
        (text.size() >= prefix.size()) && detail::equalsIgnoreCase(text.substr(0U, prefix.size()), prefix);
    if (present) {
        text.remove_prefix(prefix.size());
    }
    return present;
}

[[nodiscard]] std::uint8_t selectRadix(std::string_view& text, IntBase base) noexcept {
    if (base == IntBase::Dec) {
        return kDecimalRadix;
    }
    if (base == IntBase::Hex) {
        static_cast<void>(stripPrefixIgnoreCase(text, "0x"));
        return kHexRadix;
    }
    if (base == IntBase::Bin) {
        static_cast<void>(stripPrefixIgnoreCase(text, "0b"));
        return kBinaryRadix;
    }
    if (stripPrefixIgnoreCase(text, "0x")) {
        return kHexRadix;
    }
    if (stripPrefixIgnoreCase(text, "0b")) {
        return kBinaryRadix;
    }
    return kDecimalRadix;
}

[[nodiscard]] std::optional<std::uint8_t> parseHexPair(std::string_view pair) noexcept {
    const std::optional<std::uint64_t> value = detail::parseIntegerBits(pair, IntBase::Hex, kByteLimits);
    if (!value.has_value()) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(*value);
}

[[nodiscard]] std::optional<std::uint8_t> parseOctet(std::string_view part) noexcept {
    if ((part.size() > 1U) && (part.front() == '0')) {
        return std::nullopt;
    }
    const std::optional<std::uint64_t> value = detail::parseIntegerBits(part, IntBase::Dec, kByteLimits);
    if (!value.has_value()) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(*value);
}

class Cursor {
public:
    explicit Cursor(std::string_view text) noexcept : text_{text} {}

    [[nodiscard]] bool atEnd() const noexcept { return pos_ >= text_.size(); }

    [[nodiscard]] bool consumeOneOf(std::string_view chars) noexcept {
        const bool hit = (!atEnd()) && (chars.find(text_[pos_]) != std::string_view::npos);
        if (hit) {
            ++pos_;
        }
        return hit;
    }

    [[nodiscard]] std::optional<bool> consumeSign() noexcept {
        if (consumeOneOf("-")) {
            return true;
        }
        if (consumeOneOf("+")) {
            return false;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::string_view rest() const noexcept { return text_.substr(pos_); }

    [[nodiscard]] std::optional<std::uint8_t> consumeDigit() noexcept {
        if (atEnd() || !isDecimalDigit(text_[pos_])) {
            return std::nullopt;
        }
        const auto digit = static_cast<std::uint8_t>(text_[pos_] - '0');
        ++pos_;
        return digit;
    }

private:
    std::string_view text_;
    std::size_t pos_{0U};
};

struct Mantissa {
    std::uint64_t digits{0U};
    std::int32_t exponent{0};
    bool anyDigit{false};
};

void appendDigit(Mantissa& mantissa, std::uint8_t digit, bool fractional) noexcept {
    mantissa.anyDigit = true;
    if (mantissa.digits < kMantissaLimit) {
        mantissa.digits = (mantissa.digits * kDecimalRadix) + digit;
        mantissa.exponent -= fractional ? 1 : 0;
    } else {
        mantissa.exponent += fractional ? 0 : 1;
    }
}

[[nodiscard]] std::optional<std::int32_t> parseExponent(Cursor& cursor) noexcept {
    if (!cursor.consumeOneOf("eE")) {
        return 0;
    }
    const bool negative = cursor.consumeSign().value_or(false);
    std::int32_t value{0};
    bool anyDigit{false};
    for (std::optional<std::uint8_t> digit = cursor.consumeDigit(); digit.has_value(); digit = cursor.consumeDigit()) {
        anyDigit = true;
        if (value < kExponentCap) {
            value = (value * static_cast<std::int32_t>(kDecimalRadix)) + static_cast<std::int32_t>(*digit);
        }
    }
    if (!anyDigit) {
        return std::nullopt;
    }
    return negative ? -value : value;
}

[[nodiscard]] double scaleByPowerOfTen(std::uint64_t digits, std::int32_t exponent) noexcept {
    if (digits == 0U) {
        return 0.0;
    }
    const std::int32_t magnitude = (exponent < 0) ? -exponent : exponent;
    std::int32_t remaining = (magnitude > kExponentClamp) ? kExponentClamp : magnitude;
    auto value = static_cast<double>(digits);
    // Bounded chunks: a single 10^magnitude would reach +inf at 10^309 and flush
    // representable results (DBL_MIN, subnormals) to 0 before the division.
    while (remaining > 0) {
        const std::int32_t chunk = (remaining > kMaxPowerStep) ? kMaxPowerStep : remaining;
        double power{1.0};
        for (std::int32_t i{0}; i < chunk; ++i) {
            power *= kTen;
        }
        value = (exponent < 0) ? (value / power) : (value * power);
        remaining -= chunk;
    }
    return value;
}

[[nodiscard]] std::optional<double> parseNonFinite(std::string_view text) noexcept {
    if (detail::equalsIgnoreCase(text, "inf") || detail::equalsIgnoreCase(text, "infinity")) {
        return std::numeric_limits<double>::infinity();
    }
    if (detail::equalsIgnoreCase(text, "nan")) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return std::nullopt;
}

}  // namespace

namespace detail {

bool equalsIgnoreCase(std::string_view lhs, std::string_view rhs) noexcept {
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (std::size_t i{0U}; i < lhs.size(); ++i) {
        if (toLowerAscii(lhs[i]) != toLowerAscii(rhs[i])) {
            return false;
        }
    }
    return true;
}

bool namesEqual(std::string_view lhs, std::string_view rhs, bool caseSensitive) noexcept {
    return caseSensitive ? (lhs == rhs) : equalsIgnoreCase(lhs, rhs);
}

std::optional<std::uint64_t> parseIntegerBits(std::string_view text, IntBase base, IntegerLimits limits) noexcept {
    std::string_view rest{text};
    const bool negative = (!rest.empty()) && (rest.front() == '-');
    if (negative) {
        if (limits.negativeMax == 0U) {
            return std::nullopt;
        }
        rest.remove_prefix(1U);
    }
    const std::uint8_t radix = selectRadix(rest, base);
    if (rest.empty()) {
        return std::nullopt;
    }
    const std::uint64_t limit = negative ? limits.negativeMax : limits.positiveMax;
    std::uint64_t accumulator{0U};
    for (const char c : rest) {
        const std::uint8_t digit = digitValue(c);
        if (digit >= radix) {
            return std::nullopt;
        }
        if (accumulator > ((limit - digit) / radix)) {
            return std::nullopt;
        }
        accumulator = (accumulator * radix) + digit;
    }
    return negative ? (0U - accumulator) : accumulator;
}

std::optional<double> parseDouble(std::string_view text, bool allowNonFinite) noexcept {
    Cursor cursor{text};
    const bool negative = cursor.consumeSign().value_or(false);
    if (allowNonFinite) {
        const std::optional<double> special = parseNonFinite(cursor.rest());
        if (special.has_value()) {
            return negative ? -*special : *special;
        }
    }
    Mantissa mantissa{};
    for (std::optional<std::uint8_t> digit = cursor.consumeDigit(); digit.has_value(); digit = cursor.consumeDigit()) {
        appendDigit(mantissa, *digit, false);
    }
    if (cursor.consumeOneOf(".")) {
        for (std::optional<std::uint8_t> digit = cursor.consumeDigit(); digit.has_value();
             digit = cursor.consumeDigit()) {
            appendDigit(mantissa, *digit, true);
        }
    }
    if (!mantissa.anyDigit) {
        return std::nullopt;
    }
    const std::optional<std::int32_t> exponent = parseExponent(cursor);
    if ((!exponent.has_value()) || (!cursor.atEnd())) {
        return std::nullopt;
    }
    const double value = scaleByPowerOfTen(mantissa.digits, mantissa.exponent + *exponent);
    if (std::isinf(value)) {
        return std::nullopt;
    }
    return negative ? -value : value;
}

std::optional<std::size_t> parseHexBytesInto(std::string_view text, std::span<std::uint8_t> out) noexcept {
    std::string_view rest{text};
    static_cast<void>(stripPrefixIgnoreCase(rest, "0x"));
    if (rest.empty()) {
        return std::nullopt;
    }
    const bool separated = rest.find(':') != std::string_view::npos;
    const std::size_t stride = separated ? kSeparatedStride : kHexPairLength;
    const std::size_t padded = rest.size() + (separated ? 1U : 0U);
    if ((padded % stride) != 0U) {
        return std::nullopt;
    }
    const std::size_t count = padded / stride;
    if (count > out.size()) {
        return std::nullopt;
    }
    for (std::size_t i{0U}; i < count; ++i) {
        const std::size_t at = i * stride;
        if (separated && (i > 0U) && (rest[at - 1U] != ':')) {
            return std::nullopt;
        }
        const std::optional<std::uint8_t> byte = parseHexPair(rest.substr(at, kHexPairLength));
        if (!byte.has_value()) {
            return std::nullopt;
        }
        out[i] = *byte;
    }
    return count;
}

}  // namespace detail

std::optional<bool> parseBool(std::string_view text, bool strict) noexcept {
    const auto* const found = std::ranges::find_if(kBoolWords, [text, strict](const BoolWord& entry) {
        return (entry.strictAllowed || !strict) && detail::equalsIgnoreCase(text, entry.word);
    });
    if (found == kBoolWords.end()) {
        return std::nullopt;
    }
    return found->value;
}

std::optional<IPv4Addr> parseIPv4(std::string_view text) noexcept {
    IPv4Addr addr{};
    const std::span<std::uint8_t> octets{addr.octets};
    std::string_view rest{text};
    for (std::size_t i{0U}; i < kIPv4Octets; ++i) {
        const std::size_t dot = rest.find('.');
        const bool last = (i + 1U) == kIPv4Octets;
        if (last != (dot == std::string_view::npos)) {
            return std::nullopt;
        }
        const std::optional<std::uint8_t> octet = parseOctet(rest.substr(0U, dot));
        if (!octet.has_value()) {
            return std::nullopt;
        }
        octets[i] = *octet;
        rest = rest.substr(last ? rest.size() : (dot + 1U));
    }
    return addr;
}

std::optional<MacAddress> parseMac(std::string_view text) noexcept {
    if (text.size() != kMacTextLength) {
        return std::nullopt;
    }
    const char separator = text[kMacSeparatorIndex];
    if ((separator != ':') && (separator != '-')) {
        return std::nullopt;
    }
    MacAddress mac{};
    const std::span<std::uint8_t> bytes{mac.bytes};
    for (std::size_t i{0U}; i < bytes.size(); ++i) {
        const std::size_t at = i * kSeparatedStride;
        if ((i > 0U) && (text[at - 1U] != separator)) {
            return std::nullopt;
        }
        const std::optional<std::uint8_t> byte = parseHexPair(text.substr(at, kHexPairLength));
        if (!byte.has_value()) {
            return std::nullopt;
        }
        bytes[i] = *byte;
    }
    return mac;
}

}  // namespace ConsoleCore
