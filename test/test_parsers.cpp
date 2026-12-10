#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

#include "ConsoleCore/Parsers.h"
#include "test_harness.h"

using ConsoleCore::IntBase;
using ConsoleCore::IPv4Addr;
using ConsoleCore::MacAddress;
using ConsoleCore::parseBool;
using ConsoleCore::parseFloat;
using ConsoleCore::parseHexBytes;
using ConsoleCore::parseInt;
using ConsoleCore::parseIPv4;
using ConsoleCore::parseMac;

TEST_CASE(parse_int_decimal_and_limits) {
    CHECK(parseInt<std::int8_t>("127") == std::int8_t{127});
    CHECK(parseInt<std::int8_t>("-128") == std::int8_t{-128});
    CHECK(!parseInt<std::int8_t>("128"));
    CHECK(!parseInt<std::int8_t>("-129"));
    CHECK(parseInt<std::uint8_t>("255") == std::uint8_t{255});
    CHECK(!parseInt<std::uint8_t>("256"));
    CHECK(!parseInt<std::uint8_t>("-1"));
    CHECK(!parseInt<std::uint8_t>("-0"));
    CHECK(parseInt<std::int32_t>("-2147483648") == std::numeric_limits<std::int32_t>::min());
    CHECK(!parseInt<std::int32_t>("2147483648"));
    CHECK(parseInt<std::int64_t>("-9223372036854775808") == std::numeric_limits<std::int64_t>::min());
    CHECK(!parseInt<std::int64_t>("9223372036854775808"));
    CHECK(parseInt<std::uint64_t>("18446744073709551615") == std::numeric_limits<std::uint64_t>::max());
    CHECK(!parseInt<std::uint64_t>("18446744073709551616"));
}

TEST_CASE(parse_int_rejects_malformed_text) {
    CHECK(!parseInt<std::int32_t>(""));
    CHECK(!parseInt<std::int32_t>("-"));
    CHECK(!parseInt<std::int32_t>(" 1"));
    CHECK(!parseInt<std::int32_t>("1 "));
    CHECK(!parseInt<std::int32_t>("+1"));
    CHECK(!parseInt<std::int32_t>("1:"));
    CHECK(!parseInt<std::int32_t>("12a"));
    CHECK(!parseInt<std::int32_t>("0x"));
    CHECK(!parseInt<std::int32_t>("0xG"));
    CHECK(!parseInt<std::int32_t>("0x`"));
}

TEST_CASE(parse_int_bases) {
    CHECK(parseInt<std::int32_t>("010") == 10);
    CHECK(parseInt<std::int32_t>("7") == 7);
    CHECK(parseInt<std::int32_t>("0x1f") == 31);
    CHECK(parseInt<std::int32_t>("0XFF") == 255);
    CHECK(parseInt<std::int32_t>("-0x10") == -16);
    CHECK(parseInt<std::int32_t>("0b101") == 5);
    CHECK(parseInt<std::int32_t>("0B11") == 3);
    CHECK(!parseInt<std::int32_t>("0b102"));
    CHECK(parseInt<std::uint32_t>("ff", IntBase::Hex) == 255U);
    CHECK(parseInt<std::uint32_t>("0xff", IntBase::Hex) == 255U);
    CHECK(parseInt<std::uint32_t>("101", IntBase::Bin) == 5U);
    CHECK(parseInt<std::uint32_t>("0b101", IntBase::Bin) == 5U);
    CHECK(parseInt<std::uint32_t>("0101", IntBase::Dec) == 101U);
    CHECK(!parseInt<std::uint32_t>("0x1", IntBase::Dec));
    CHECK(!parseInt<std::uint32_t>("12", IntBase::Bin));
}

TEST_CASE(parse_float_finite_values) {
    CHECK(parseFloat<double>("1.5") == 1.5);
    CHECK(parseFloat<double>("-2") == -2.0);
    CHECK(parseFloat<double>("+0.25") == 0.25);
    CHECK(parseFloat<double>(".5") == 0.5);
    CHECK(parseFloat<double>("5.") == 5.0);
    CHECK(parseFloat<double>("1e3") == 1000.0);
    CHECK(parseFloat<double>("2.5E-2") == 0.025);
    CHECK(parseFloat<double>("3e+2") == 300.0);
    CHECK(parseFloat<double>("0e500") == 0.0);
    CHECK(parseFloat<double>("1e-999") == 0.0);
    CHECK(parseFloat<double>("1.5", true) == 1.5);
    const std::optional<double> longInteger = parseFloat<double>("12345678901234567890123");
    CHECK(longInteger.has_value() && (std::fabs(*longInteger - 1.2345678901234568e22) < 1e7));
    const std::optional<double> longFraction = parseFloat<double>("1.00000000000000000000001");
    CHECK(longFraction.has_value() && (std::fabs(*longFraction - 1.0) < 1e-12));
}

namespace {

bool parsesNear(const char* text, double expected) {
    const std::optional<double> value = parseFloat<double>(text);
    return value.has_value() && (*value > 0.0) && (std::fabs(*value - expected) <= (expected * 1e-12));
}

}  // namespace

TEST_CASE(parse_float_tiny_normals_and_subnormals) {
    CHECK(parsesNear("1.234567890123456e-300", 1.234567890123456e-300));
    CHECK(parsesNear("2.2250738585072014e-308", std::numeric_limits<double>::min()));
    CHECK(parsesNear("1.0e-308", 1.0e-308));
    CHECK(parsesNear("1e-310", 1e-310));
    CHECK(parseFloat<double>("5e-324") == std::numeric_limits<double>::denorm_min());
    CHECK(parseFloat<double>("1e-999") == 0.0);
    CHECK(!parseFloat<double>("1e400"));
    CHECK(!parseFloat<double>("1e999999"));
}

TEST_CASE(parse_float_rejects_malformed_and_out_of_range) {
    CHECK(!parseFloat<double>(""));
    CHECK(!parseFloat<double>("-"));
    CHECK(!parseFloat<double>("."));
    CHECK(!parseFloat<double>("abc"));
    CHECK(!parseFloat<double>("1.5x"));
    CHECK(!parseFloat<double>("1e"));
    CHECK(!parseFloat<double>("1e+"));
    CHECK(!parseFloat<double>(" 1"));
    CHECK(!parseFloat<double>("1e400"));
    CHECK(!parseFloat<double>("1e9999999"));
    CHECK(!parseFloat<double>("nan"));
    CHECK(!parseFloat<double>("inf"));
}

TEST_CASE(parse_float_non_finite_opt_in) {
    const std::optional<double> nan = parseFloat<double>("NaN", true);
    CHECK(nan.has_value() && std::isnan(*nan));
    CHECK(parseFloat<double>("-inf", true) == -std::numeric_limits<double>::infinity());
    CHECK(parseFloat<double>("Infinity", true) == std::numeric_limits<double>::infinity());
    CHECK(!parseFloat<double>("infx", true));
}

TEST_CASE(parse_float_single_precision_range) {
    CHECK(parseFloat<float>("1.25") == 1.25F);
    CHECK(parseFloat<float>("-3.5") == -3.5F);
    CHECK(!parseFloat<float>("1e39"));
    CHECK(!parseFloat<float>("-1e39"));
    CHECK(!parseFloat<float>("x"));
    CHECK(parseFloat<float>("inf", true) == std::numeric_limits<float>::infinity());
}

TEST_CASE(parse_bool_flexible_and_strict) {
    CHECK(parseBool("TRUE") == true);
    CHECK(parseBool("Off") == false);
    CHECK(parseBool("1") == true);
    CHECK(parseBool("disable") == false);
    CHECK(parseBool("false", true) == false);
    CHECK(!parseBool("yes", true));
    CHECK(!parseBool("maybe"));
    CHECK(!parseBool("tru"));
}

TEST_CASE(parse_ipv4_strict_octets) {
    CHECK(parseIPv4("192.168.1.254") == IPv4Addr{{192U, 168U, 1U, 254U}});
    CHECK(parseIPv4("0.0.0.0") == IPv4Addr{});
    CHECK(!(parseIPv4("0.0.0.1") == IPv4Addr{}));
    CHECK(!parseIPv4("1.2.3"));
    CHECK(!parseIPv4("1.2.3.4.5"));
    CHECK(!parseIPv4("1.2.3.256"));
    CHECK(!parseIPv4("01.2.3.4"));
    CHECK(!parseIPv4("1..3.4"));
    CHECK(!parseIPv4("1.2.3.a"));
    CHECK(!parseIPv4(""));
}

TEST_CASE(parse_mac_consistent_separator) {
    const MacAddress expected{{0xAAU, 0xBBU, 0xCCU, 0x01U, 0x02U, 0xFFU}};
    CHECK(parseMac("AA:BB:CC:01:02:ff") == expected);
    CHECK(parseMac("aa-bb-cc-01-02-FF") == expected);
    CHECK(!(parseMac("aa-bb-cc-01-02-FE") == expected));
    CHECK(!parseMac("AA:BB-CC:01:02:FF"));
    CHECK(!parseMac("AAxBBxCCx01x02xFF"));
    CHECK(!parseMac("GG:BB:CC:01:02:FF"));
    CHECK(!parseMac("AA:BB:CC:01:02"));
}

TEST_CASE(parse_hex_bytes_plain_and_separated) {
    const auto plain = parseHexBytes<4U>("0xDEADbeef");
    CHECK(plain.has_value() && (plain->size == 4U) && (plain->span()[3] == 0xEFU));
    const auto bare = parseHexBytes<4U>("0102");
    CHECK(bare.has_value() && (bare->span().size() == 2U) && (bare->data[1] == 0x02U));
    const auto separated = parseHexBytes<8U>("AA:bb:01");
    CHECK(separated.has_value() && (separated->size == 3U) && (separated->data[1] == 0xBBU));
    CHECK(!parseHexBytes<4U>(""));
    CHECK(!parseHexBytes<4U>("0x"));
    CHECK(!parseHexBytes<4U>("ABC"));
    CHECK(!parseHexBytes<4U>("0102030405"));
    CHECK(!parseHexBytes<4U>("ZZ"));
    CHECK(!parseHexBytes<8U>("AA:B"));
    CHECK(!parseHexBytes<8U>("AA:BBxCC"));
}
