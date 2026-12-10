#ifndef CONSOLECORE_TYPES_H
#define CONSOLECORE_TYPES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ConsoleCore {

enum class IntBase : std::uint8_t { Auto, Dec, Hex, Bin };

struct IPv4Addr {
    std::array<std::uint8_t, 4U> octets{};

    [[nodiscard]] friend constexpr bool operator==(const IPv4Addr& lhs, const IPv4Addr& rhs) noexcept = default;
};

struct MacAddress {
    std::array<std::uint8_t, 6U> bytes{};

    [[nodiscard]] friend constexpr bool operator==(const MacAddress& lhs, const MacAddress& rhs) noexcept = default;
};

template <std::size_t MaxN>
struct FixedBytes {
    static_assert(MaxN > 0U, "FixedBytes needs a capacity of at least one byte");

    std::array<std::uint8_t, MaxN> data{};
    std::size_t size{0U};

    [[nodiscard]] constexpr std::span<const std::uint8_t> span() const noexcept {
        return std::span<const std::uint8_t>{data}.first(size);
    }
};

}  // namespace ConsoleCore

#endif  // CONSOLECORE_TYPES_H
