#ifndef CONSOLECORE_ENUM_H
#define CONSOLECORE_ENUM_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <type_traits>

#include "Output.h"
#include "Parsers.h"

namespace ConsoleCore {

template <typename E>
struct EnumEntry {
    E value;
    std::string_view name;
};

// Specialise per enum:
//   template <> struct ConsoleCore::EnumTraits<LogLevel> {
//       static constexpr auto entries = makeEnumMap<LogLevel>({{LogLevel::Debug, "debug"}, ...});
//   };
template <typename E>
struct EnumTraits;

namespace detail {

// Declared, never defined, never constexpr: see Config.h.
void enum_error_empty_name() noexcept;
void enum_error_whitespace_in_name() noexcept;
void enum_error_duplicate_value() noexcept;
void enum_error_duplicate_name() noexcept;

[[nodiscard]] consteval char foldAsciiCase(char c) noexcept {
    return ((c >= 'A') && (c <= 'Z')) ? static_cast<char>((c - 'A') + 'a') : c;
}

[[nodiscard]] consteval bool sameNameIgnoringCase(std::string_view lhs, std::string_view rhs) noexcept {
    bool same = lhs.size() == rhs.size();
    for (std::size_t i{0U}; same && (i < lhs.size()); ++i) {
        same = foldAsciiCase(lhs[i]) == foldAsciiCase(rhs[i]);
    }
    return same;
}

[[nodiscard]] consteval bool hasWhitespace(std::string_view name) noexcept {
    return name.find_first_of(" \t\r\n\v\f") != std::string_view::npos;
}

}  // namespace detail

template <typename E, std::size_t N>
// A C array reference is the only parameter that deduces N from a braced list (as std::to_array does).
// NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
[[nodiscard]] consteval std::array<EnumEntry<E>, N> makeEnumMap(const EnumEntry<E> (&entries)[N]) noexcept {
    static_assert(std::is_enum_v<E>, "makeEnumMap: E must be an enumeration");
    static_assert(N > 0U, "makeEnumMap: the map must not be empty");
    std::array<EnumEntry<E>, N> map{};
    for (std::size_t i{0U}; i < N; ++i) {
        const EnumEntry<E>& entry = entries[i];
        if (entry.name.empty()) {
            detail::enum_error_empty_name();
        }
        if (detail::hasWhitespace(entry.name)) {
            detail::enum_error_whitespace_in_name();
        }
        for (std::size_t j{0U}; j < i; ++j) {
            if (entries[j].value == entry.value) {
                detail::enum_error_duplicate_value();
            }
            if (detail::sameNameIgnoringCase(entries[j].name, entry.name)) {
                detail::enum_error_duplicate_name();
            }
        }
        map.at(i) = entry;
    }
    return map;
}

template <typename E>
[[nodiscard]] std::optional<E> parseEnum(std::string_view text, bool caseSensitive = false) noexcept {
    const auto& entries = EnumTraits<E>::entries;
    const auto* const found = std::ranges::find_if(entries, [text, caseSensitive](const EnumEntry<E>& entry) {
        return detail::namesEqual(text, entry.name, caseSensitive);
    });
    if (found == entries.end()) {
        return std::nullopt;
    }
    return found->value;
}

template <typename E>
[[nodiscard]] std::string_view enumToString(E value) noexcept {
    const auto& entries = EnumTraits<E>::entries;
    const auto* const found =
        std::ranges::find_if(entries, [value](const EnumEntry<E>& entry) { return entry.value == value; });
    if (found == entries.end()) {
        return {};
    }
    return found->name;
}

template <typename E>
void writeEnumOptions(OutputWriter& out, std::string_view separator = "|") noexcept {
    std::string_view pending{};
    for (const EnumEntry<E>& entry : EnumTraits<E>::entries) {
        out.write(pending);
        out.write(entry.name);
        pending = separator;
    }
}

}  // namespace ConsoleCore

#endif  // CONSOLECORE_ENUM_H
