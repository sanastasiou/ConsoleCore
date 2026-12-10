#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

#include "ConsoleCore/Output.h"
#include "test_harness.h"

using ConsoleCore::Color;
using ConsoleCore::Hex;
using ConsoleCore::IPv4Addr;
using ConsoleCore::MacAddress;
using ConsoleCore::OutputWriter;
using harness::RecordingOutput;

namespace {

class CountingOutput final : public ConsoleCore::IOutput {
public:
    void write(std::string_view data) noexcept override { chars_ += data.size(); }
    void putChar(char /*c*/) noexcept override { ++chars_; }
    void flush() noexcept override { ++flushes_; }
    [[nodiscard]] std::size_t chars() const noexcept { return chars_; }
    [[nodiscard]] int flushes() const noexcept { return flushes_; }

private:
    std::size_t chars_{0U};
    int flushes_{0};
};

}  // namespace

TEST_CASE(output_integers) {
    RecordingOutput sink;
    OutputWriter out{sink};
    out.writeUnsigned(0U);
    out.putChar(' ');
    out.writeUnsigned(std::numeric_limits<std::uint64_t>::max());
    out.putChar(' ');
    out.writeSigned(-42);
    out.putChar(' ');
    out.writeSigned(std::numeric_limits<std::int64_t>::min());
    out.putChar(' ');
    out.writeSigned(7);
    CHECK(sink.text() == "0 18446744073709551615 -42 -9223372036854775808 7");
}

TEST_CASE(output_hex_padding_and_clamp) {
    RecordingOutput sink;
    OutputWriter out{sink};
    out.writeHex(0xBEEFU);
    out.putChar(' ');
    out.writeHex(0U, 4U);
    out.putChar(' ');
    out.writeHex(0xAU, 2U);
    CHECK(sink.text() == "0xBEEF 0x0000 0x0A");
    sink.clear();
    out.writeBinary(5U);
    out.putChar(' ');
    out.writeBinary(0U);
    CHECK(sink.text() == "0b101 0b0");
    sink.clear();
    out.writeHex(1U, 200U);
    CHECK(sink.text().size() == 66U);
    CHECK(sink.text().substr(64U) == "01");
}

TEST_CASE(output_float_fixed_point) {
    RecordingOutput sink;
    OutputWriter out{sink};
    out.writeFloat(3.14159, 2U);
    out.putChar(' ');
    out.writeFloat(-2.5, 1U);
    out.putChar(' ');
    out.writeFloat(0.0005, 3U);
    out.putChar(' ');
    out.writeFloat(9.6, 0U);
    out.putChar(' ');
    out.writeFloat(1.0, 12U);
    CHECK(sink.text() == "3.14 -2.5 0.001 10 1.000000000");
}

TEST_CASE(output_float_special_values) {
    RecordingOutput sink;
    OutputWriter out{sink};
    out.writeFloat(std::numeric_limits<double>::quiet_NaN());
    out.putChar(' ');
    out.writeFloat(std::numeric_limits<double>::infinity());
    out.putChar(' ');
    out.writeFloat(-std::numeric_limits<double>::infinity());
    out.putChar(' ');
    out.writeFloat(1e30);
    CHECK(sink.text() == "nan inf -inf ovf");
}

TEST_CASE(output_bool_ip_mac_bytes) {
    RecordingOutput sink;
    OutputWriter out{sink};
    out.writeBool(true);
    out.putChar(' ');
    out.writeBool(false);
    out.putChar(' ');
    out.writeIPv4(IPv4Addr{{192U, 168U, 0U, 255U}});
    out.putChar(' ');
    out.writeMac(MacAddress{{0x00U, 0x1AU, 0x2BU, 0x3CU, 0x4DU, 0xFFU}});
    out.putChar(' ');
    const std::array<std::uint8_t, 3U> bytes{0xDEU, 0xADU, 0x01U};
    out.writeHexBytes(bytes);
    out.putChar(' ');
    out.writeHexBytes(bytes, "-");
    out.writeHexBytes({});
    CHECK(sink.text() == "true false 192.168.0.255 00:1A:2B:3C:4D:FF DEAD01 DE-AD-01");
}

TEST_CASE(output_colors_toggle_at_runtime) {
    RecordingOutput sink;
    OutputWriter out{sink};
    CHECK(out.colorEnabled());
    out.setColor(Color::Red);
    out.setColor(Color::Reset);
    CHECK(sink.text() == "\x1b[31m\x1b[0m");
    sink.clear();
    out.setColorEnabled(false);
    CHECK(!out.colorEnabled());
    out.setColor(Color::Green);
    CHECK(sink.text().empty());

    RecordingOutput plainSink;
    OutputWriter plain{plainSink, false};
    plain.print(Color::Bold, "x");
    CHECK(plainSink.text() == "x");
}

TEST_CASE(output_print_folds_every_value_type) {
    RecordingOutput sink;
    OutputWriter out{sink};
    const std::string_view view{"sv"};
    const std::uint8_t small = 200U;
    const std::int16_t negative = -300;
    out.print("a=", 1, ' ', view, ' ', true, ' ', small, ' ', negative, ' ', 1.5, ' ', 2.25F, ' ', Hex{0x1FU, 4U});
    out.print();
    out.println(' ', IPv4Addr{{10U, 0U, 0U, 1U}}, ' ', MacAddress{}, Color::Cyan);
    CHECK(sink.text() == "a=1 sv true 200 -300 1.500 2.250 0x001F 10.0.0.1 00:00:00:00:00:00\x1b[36m\r\n");
}

TEST_CASE(output_flush_and_base_defaults) {
    RecordingOutput sink;
    OutputWriter out{sink};
    out.flush();
    out.newline();
    CHECK(sink.text() == "\r\n");

    CountingOutput counting;
    OutputWriter countingOut{counting};
    countingOut.putChar('z');
    countingOut.write("abc");
    countingOut.flush();
    CHECK(counting.chars() == 4U);
    CHECK(counting.flushes() == 1);
}
