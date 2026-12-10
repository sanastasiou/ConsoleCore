#include <array>
#include <span>
#include <string_view>

#include "ConsoleCore/CommandLine.h"
#include "test_harness.h"

using ConsoleCore::CommandLine;
using ConsoleCore::Token;
using ConsoleCore::TokenizeError;
using ConsoleCore::unescapeToken;

TEST_CASE(tokenize_blank_separated_words) {
    CommandLine<4U> cmd;
    CHECK(cmd.tokenize("  net \t port  8080 ") == TokenizeError::Ok);
    CHECK(cmd.size() == 3U);
    CHECK(cmd.token(0U) == "net");
    CHECK(cmd.token(1U) == "port");
    CHECK(cmd.token(2U) == "8080");
    CHECK(cmd.token(3U).empty());
    CHECK(!cmd.tokens()[0].quoted);

    CHECK(cmd.tokenize("") == TokenizeError::Ok);
    CHECK(cmd.size() == 0U);
    CHECK(cmd.tokenize(" \t ") == TokenizeError::Ok);
    CHECK(cmd.tokens().empty());
}

TEST_CASE(tokenize_never_mutates_and_views_input) {
    const std::string_view line{"wifi ssid"};
    CommandLine<2U> cmd;
    CHECK(cmd.tokenize(line) == TokenizeError::Ok);
    CHECK(cmd.token(1U).data() == line.substr(5U).data());
    CHECK(cmd.token(cmd.size()).empty());
    CHECK(line == "wifi ssid");
}

TEST_CASE(tokenize_quoted_strings) {
    CommandLine<4U> cmd;
    CHECK(cmd.tokenize(R"(wifi "My SSID" "" x)") == TokenizeError::Ok);
    CHECK(cmd.size() == 4U);
    CHECK(cmd.token(1U) == "My SSID");
    CHECK(cmd.tokens()[1].quoted);
    CHECK(!cmd.tokens()[1].escaped);
    CHECK(cmd.token(2U).empty());
    CHECK(cmd.token(3U) == "x");
}

TEST_CASE(tokenize_escapes_inside_quotes) {
    CommandLine<2U> cmd;
    CHECK(cmd.tokenize(R"(say "a \"b\" c\\")") == TokenizeError::Ok);
    const Token& token = cmd.tokens()[1];
    CHECK(token.escaped);
    CHECK(token.text == R"(a \"b\" c\\)");

    std::array<char, 16U> scratch{};
    const auto decoded = unescapeToken(token, scratch);
    CHECK(decoded.has_value() && (*decoded == R"(a "b" c\)"));

    std::array<char, 3U> tiny{};
    CHECK(!unescapeToken(token, tiny));

    const Token plain = cmd.tokens()[0];
    const auto same = unescapeToken(plain, tiny);
    CHECK(same.has_value() && (same->data() == plain.text.data()));
}

TEST_CASE(tokenize_errors) {
    CommandLine<2U> cmd;
    CHECK(cmd.tokenize(R"(say "open)") == TokenizeError::UnterminatedQuote);
    CHECK(cmd.tokenize(R"(say "open\)") == TokenizeError::UnterminatedQuote);
    CHECK(cmd.tokenize("a b c") == TokenizeError::TooManyTokens);
    CHECK(cmd.size() == 2U);
}
