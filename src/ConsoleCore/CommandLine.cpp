#include "CommandLine.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace ConsoleCore {

namespace {

struct Scan {
    Token token;
    std::size_t next{0U};
};

[[nodiscard]] bool isBlank(char c) noexcept { return (c == ' ') || (c == '\t'); }

[[nodiscard]] std::size_t skipBlanks(std::string_view line, std::size_t start) noexcept {
    std::size_t pos{start};
    while ((pos < line.size()) && isBlank(line[pos])) {
        ++pos;
    }
    return pos;
}

[[nodiscard]] Scan scanBare(std::string_view line, std::size_t start) noexcept {
    std::size_t pos{start};
    while ((pos < line.size()) && !isBlank(line[pos])) {
        ++pos;
    }
    return Scan{.token = Token{.text = line.substr(start, pos - start), .quoted = false, .escaped = false},
                .next = pos};
}

[[nodiscard]] std::optional<Scan> scanQuoted(std::string_view line, std::size_t open) noexcept {
    const std::size_t first = open + 1U;
    bool escaped{false};
    for (std::size_t pos{first}; pos < line.size(); ++pos) {
        const char c = line[pos];
        if (c == '"') {
            return Scan{.token = Token{.text = line.substr(first, pos - first), .quoted = true, .escaped = escaped},
                        .next = pos + 1U};
        }
        if ((c == '\\') && ((pos + 1U) < line.size())) {
            escaped = true;
            ++pos;
        }
    }
    return std::nullopt;
}

}  // namespace

namespace detail {

TokenizeError tokenizeLine(std::string_view line, std::span<Token> out, std::size_t& count) noexcept {
    count = 0U;
    std::size_t pos = skipBlanks(line, 0U);
    while (pos < line.size()) {
        if (count == out.size()) {
            return TokenizeError::TooManyTokens;
        }
        const std::optional<Scan> scan =
            (line[pos] == '"') ? scanQuoted(line, pos) : std::optional<Scan>{scanBare(line, pos)};
        if (!scan.has_value()) {
            return TokenizeError::UnterminatedQuote;
        }
        out[count] = scan->token;
        ++count;
        pos = skipBlanks(line, scan->next);
    }
    return TokenizeError::Ok;
}

}  // namespace detail

std::optional<std::string_view> unescapeToken(const Token& token, std::span<char> scratch) noexcept {
    if (!token.escaped) {
        return token.text;
    }
    std::size_t used{0U};
    bool pendingEscape{false};
    for (const char c : token.text) {
        if ((!pendingEscape) && (c == '\\')) {
            pendingEscape = true;
        } else {
            if (used == scratch.size()) {
                return std::nullopt;
            }
            scratch[used] = c;
            ++used;
            pendingEscape = false;
        }
    }
    return std::string_view{scratch.data(), used};
}

}  // namespace ConsoleCore
