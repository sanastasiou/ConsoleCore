#ifndef CONSOLECORE_PARSERS_H
#define CONSOLECORE_PARSERS_H

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include "Types.h"

namespace ConsoleCore {

namespace detail {

struct IntegerLimits {
    std::uint64_t positiveMax;
    std::uint64_t negativeMax;
};

// Two's-complement bit pattern of the parsed value, range-checked against limits.
[[nodiscard]] std::optional<std::uint64_t> parseIntegerBits(std::string_view text, IntBase base,
                                                            IntegerLimits limits) noexcept;

[[nodiscard]] std::optional<double> parseDouble(std::string_view text, bool allowNonFinite) noexcept;

[[nodiscard]] std::optional<std::size_t> parseHexBytesInto(std::string_view text, std::span<std::uint8_t> out) noexcept;

[[nodiscard]] bool equalsIgnoreCase(std::string_view lhs, std::string_view rhs) noexcept;

[[nodiscard]] bool namesEqual(std::string_view lhs, std::string_view rhs, bool caseSensitive) noexcept;

template <typename T>
[[nodiscard]] constexpr IntegerLimits integerLimitsOf() noexcept {
    constexpr auto positiveMax = static_cast<std::uint64_t>(std::numeric_limits<T>::max());
    if constexpr (std::is_signed_v<T>) {
        return IntegerLimits{.positiveMax = positiveMax, .negativeMax = positiveMax + 1U};
    } else {
        return IntegerLimits{.positiveMax = positiveMax, .negativeMax = 0U};
    }
}

}  // namespace detail

template <std::integral T>
    requires(!std::is_same_v<T, bool>)
[[nodiscard]] std::optional<T> parseInt(std::string_view text, IntBase base = IntBase::Auto) noexcept {
    const std::optional<std::uint64_t> bits = detail::parseIntegerBits(text, base, detail::integerLimitsOf<T>());
    if (!bits.has_value()) {
        return std::nullopt;
    }
    return static_cast<T>(*bits);
}

template <std::floating_point T>
[[nodiscard]] std::optional<T> parseFloat(std::string_view text, bool allowNonFinite = false) noexcept {
    const std::optional<double> value = detail::parseDouble(text, allowNonFinite);
    if (!value.has_value()) {
        return std::nullopt;
    }
    if constexpr (std::is_same_v<T, float>) {
        constexpr double kFloatMax{static_cast<double>(std::numeric_limits<float>::max())};
        constexpr double kInfinity{std::numeric_limits<double>::infinity()};
        const double magnitude = (*value < 0.0) ? -*value : *value;
        if ((magnitude > kFloatMax) && (magnitude < kInfinity)) {
            return std::nullopt;
        }
    }
    return static_cast<T>(*value);
}

[[nodiscard]] std::optional<bool> parseBool(std::string_view text, bool strict = false) noexcept;

[[nodiscard]] std::optional<IPv4Addr> parseIPv4(std::string_view text) noexcept;

[[nodiscard]] std::optional<MacAddress> parseMac(std::string_view text) noexcept;

template <std::size_t MaxN>
[[nodiscard]] std::optional<FixedBytes<MaxN>> parseHexBytes(std::string_view text) noexcept {
    FixedBytes<MaxN> result{};
    const std::optional<std::size_t> count = detail::parseHexBytesInto(text, result.data);
    if (!count.has_value()) {
        return std::nullopt;
    }
    result.size = *count;
    return result;
}

}  // namespace ConsoleCore

#endif  // CONSOLECORE_PARSERS_H
