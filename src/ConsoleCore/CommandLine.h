#ifndef CONSOLECORE_COMMANDLINE_H
#define CONSOLECORE_COMMANDLINE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace ConsoleCore {

enum class TokenizeError : std::uint8_t { Ok, UnterminatedQuote, TooManyTokens };

struct Token {
    std::string_view text;  // view into the caller's line; quoted tokens exclude the quotes
    bool quoted{false};
    bool escaped{false};  // true when text still holds backslash escapes (see unescapeToken)
};

namespace detail {

[[nodiscard]] TokenizeError tokenizeLine(std::string_view line, std::span<Token> out, std::size_t& count) noexcept;

}  // namespace detail

// Decodes backslash escapes of a quoted token into scratch. Returns the token text
// itself when it holds no escapes, and nullopt when scratch is too small.
[[nodiscard]] std::optional<std::string_view> unescapeToken(const Token& token, std::span<char> scratch) noexcept;

// Splits a line on spaces/tabs into at most MaxTokens views of the caller's buffer.
// Never writes to the line, keeps no pointers between calls and allocates nothing.
template <std::size_t MaxTokens>
class CommandLine {
public:
    static_assert(MaxTokens > 0U, "CommandLine needs room for at least one token");

    [[nodiscard]] TokenizeError tokenize(std::string_view line) noexcept {
        return detail::tokenizeLine(line, std::span<Token>{tokens_}, count_);
    }

    [[nodiscard]] std::size_t size() const noexcept { return count_; }

    [[nodiscard]] std::span<const Token> tokens() const noexcept {
        return std::span<const Token>{tokens_}.first(count_);
    }

    // Raw token text, or an empty view when index is out of range.
    [[nodiscard]] std::string_view token(std::size_t index) const noexcept {
        if (index >= count_) {
            return {};
        }
        const std::span<const Token> view{tokens_};
        return view[index].text;
    }

private:
    std::array<Token, MaxTokens> tokens_{};
    std::size_t count_{0U};
};

}  // namespace ConsoleCore

#endif  // CONSOLECORE_COMMANDLINE_H
