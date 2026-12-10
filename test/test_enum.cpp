#include <cstdint>

#include "ConsoleCore/Enum.h"
#include "test_harness.h"

enum class LogLevel : std::uint8_t { Debug, Info, Warn, Error, Unmapped };

template <>
struct ConsoleCore::EnumTraits<LogLevel> {
    static constexpr auto entries = makeEnumMap<LogLevel>({
        {LogLevel::Debug, "debug"},
        {LogLevel::Info, "info"},
        {LogLevel::Warn, "Warn"},
        {LogLevel::Error, "error"},
    });
};

static_assert(ConsoleCore::EnumTraits<LogLevel>::entries.size() == 4U);

using ConsoleCore::enumToString;
using ConsoleCore::parseEnum;

TEST_CASE(enum_parse_case_insensitive_by_default) {
    CHECK(parseEnum<LogLevel>("DEBUG") == LogLevel::Debug);
    CHECK(parseEnum<LogLevel>("warn") == LogLevel::Warn);
    CHECK(!parseEnum<LogLevel>("verbose"));
    CHECK(!parseEnum<LogLevel>(""));
}

TEST_CASE(enum_parse_case_sensitive_opt_in) {
    CHECK(parseEnum<LogLevel>("Warn", true) == LogLevel::Warn);
    CHECK(!parseEnum<LogLevel>("warn", true));
}

TEST_CASE(enum_to_string_and_options) {
    CHECK(enumToString(LogLevel::Error) == "error");
    CHECK(enumToString(LogLevel::Unmapped).empty());

    harness::RecordingOutput sink;
    ConsoleCore::OutputWriter out{sink};
    ConsoleCore::writeEnumOptions<LogLevel>(out);
    out.putChar(' ');
    ConsoleCore::writeEnumOptions<LogLevel>(out, ", ");
    CHECK(sink.text() == "debug|info|Warn|error debug, info, Warn, error");
}
