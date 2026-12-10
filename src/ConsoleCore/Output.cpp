#include "Output.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace ConsoleCore {

namespace {

constexpr std::string_view kDigitChars{"0123456789ABCDEF"};
constexpr std::size_t kMaxDigits{64U};
constexpr std::uint8_t kDecimal{10U};
constexpr std::uint8_t kHexadecimal{16U};
constexpr std::uint8_t kBinary{2U};
constexpr std::uint8_t kHexByteDigits{2U};
constexpr std::uint8_t kMaxDecimals{9U};
constexpr double kRoundingHalf{0.5};
constexpr double kTwoPow64{18446744073709551616.0};

constexpr std::array<std::uint64_t, kMaxDecimals + 1U> kPow10{1U,      10U,      100U,      1000U,      10000U,
                                                              100000U, 1000000U, 10000000U, 100000000U, 1000000000U};

constexpr std::array<std::string_view, 8U> kAnsiCodes{"\x1b[0m",  "\x1b[31m", "\x1b[32m", "\x1b[33m",
                                                      "\x1b[34m", "\x1b[35m", "\x1b[36m", "\x1b[1m"};

}  // namespace

void IOutput::putChar(char c) noexcept { write(std::string_view{&c, 1U}); }

void IOutput::flush() noexcept {}

OutputWriter::OutputWriter(IOutput& sink, bool colorEnabled) noexcept : sink_{&sink}, colorEnabled_{colorEnabled} {}

void OutputWriter::write(std::string_view text) noexcept { sink_->write(text); }

void OutputWriter::writeText(const char* text, std::size_t length) noexcept {
    const std::string_view view{text, length};
    write(view.substr(0U, view.find('\0')));
}

void OutputWriter::putChar(char c) noexcept { sink_->putChar(c); }

void OutputWriter::newline() noexcept { sink_->write("\r\n"); }

void OutputWriter::flush() noexcept { sink_->flush(); }

void OutputWriter::writeDigits(std::uint64_t value, DigitFormat format) noexcept {
    std::array<char, kMaxDigits> buffer{};
    const std::span<char> out{buffer};
    const std::size_t width = (static_cast<std::size_t>(format.minDigits) > kMaxDigits) ? kMaxDigits : format.minDigits;
    std::size_t pos{kMaxDigits};
    std::uint64_t rest{value};
    bool more{true};
    while (more) {
        --pos;
        out[pos] = kDigitChars[static_cast<std::size_t>(rest % format.radix)];
        rest /= format.radix;
        more = (rest != 0U) || ((kMaxDigits - pos) < width);
    }
    write(std::string_view{buffer.data(), buffer.size()}.substr(pos));
}

void OutputWriter::writeUnsigned(std::uint64_t value) noexcept {
    writeDigits(value, DigitFormat{.radix = kDecimal, .minDigits = 0U});
}

void OutputWriter::writeSigned(std::int64_t value) noexcept {
    std::uint64_t magnitude{static_cast<std::uint64_t>(value)};
    if (value < 0) {
        putChar('-');
        magnitude = 0U - magnitude;
    }
    writeDigits(magnitude, DigitFormat{.radix = kDecimal, .minDigits = 0U});
}

void OutputWriter::writeHex(std::uint64_t value, std::uint8_t minDigits) noexcept {
    write("0x");
    writeDigits(value, DigitFormat{.radix = kHexadecimal, .minDigits = minDigits});
}

void OutputWriter::writeBinary(std::uint64_t value) noexcept {
    write("0b");
    writeDigits(value, DigitFormat{.radix = kBinary, .minDigits = 0U});
}

void OutputWriter::writeFloat(double value, std::uint8_t decimals) noexcept {
    if (std::isnan(value)) {
        write("nan");
        return;
    }
    if (value < 0.0) {
        putChar('-');
    }
    const double magnitude = std::fabs(value);
    if (std::isinf(magnitude)) {
        write("inf");
        return;
    }
    const std::uint8_t places = (decimals > kMaxDecimals) ? kMaxDecimals : decimals;
    const std::uint64_t scale = std::span<const std::uint64_t>{kPow10}[places];
    const double scaled = (magnitude * static_cast<double>(scale)) + kRoundingHalf;
    if (scaled >= kTwoPow64) {
        write("ovf");
        return;
    }
    const auto total = static_cast<std::uint64_t>(scaled);
    writeDigits(total / scale, DigitFormat{.radix = kDecimal, .minDigits = 0U});
    if (places > 0U) {
        putChar('.');
        writeDigits(total % scale, DigitFormat{.radix = kDecimal, .minDigits = places});
    }
}

void OutputWriter::writeBool(bool value) noexcept {
    write(value ? std::string_view{"true"} : std::string_view{"false"});
}

void OutputWriter::writeIPv4(const IPv4Addr& addr) noexcept {
    std::string_view separator{};
    for (const std::uint8_t octet : addr.octets) {
        write(separator);
        writeDigits(octet, DigitFormat{.radix = kDecimal, .minDigits = 0U});
        separator = ".";
    }
}

void OutputWriter::writeMac(const MacAddress& mac) noexcept { writeHexBytes(mac.bytes, ":"); }

void OutputWriter::writeHexBytes(std::span<const std::uint8_t> bytes, std::string_view separator) noexcept {
    std::string_view pending{};
    for (const std::uint8_t byte : bytes) {
        write(pending);
        writeDigits(byte, DigitFormat{.radix = kHexadecimal, .minDigits = kHexByteDigits});
        pending = separator;
    }
}

void OutputWriter::setColor(Color color) noexcept {
    if constexpr (kAnsiCompiledIn) {
        if (colorEnabled_) {
            write(std::span<const std::string_view>{kAnsiCodes}[static_cast<std::size_t>(color)]);
        }
    }
}

void OutputWriter::setColorEnabled(bool enabled) noexcept { colorEnabled_ = enabled; }

bool OutputWriter::colorEnabled() const noexcept { return colorEnabled_; }

}  // namespace ConsoleCore
