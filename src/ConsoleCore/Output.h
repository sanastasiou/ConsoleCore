#ifndef CONSOLECORE_OUTPUT_H
#define CONSOLECORE_OUTPUT_H

#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>
#include <type_traits>

#include "Types.h"

#ifndef CONSOLE_CORE_ENABLE_ANSI
#define CONSOLE_CORE_ENABLE_ANSI 1
#endif

namespace ConsoleCore {

inline constexpr bool kAnsiCompiledIn = (CONSOLE_CORE_ENABLE_ANSI != 0);

class IOutput {
public:
    IOutput() noexcept = default;
    IOutput(const IOutput&) = delete;
    IOutput& operator=(const IOutput&) = delete;
    IOutput(IOutput&&) = delete;
    IOutput& operator=(IOutput&&) = delete;

    virtual void write(std::string_view data) noexcept = 0;
    virtual void putChar(char c) noexcept;
    virtual void flush() noexcept;

protected:
    // Non-virtual (C.35): sinks are never deleted through the base in a zero-heap
    // library, so no deleting destructor is emitted and delete-via-base won't compile.
    ~IOutput() noexcept = default;
};

class IInput {
public:
    IInput() noexcept = default;
    IInput(const IInput&) = delete;
    IInput& operator=(const IInput&) = delete;
    IInput(IInput&&) = delete;
    IInput& operator=(IInput&&) = delete;

    // 0..255 for a received byte, -1 when nothing is pending.
    [[nodiscard]] virtual std::int16_t readByte() noexcept = 0;

protected:
    ~IInput() noexcept = default;  // Non-virtual: same reason as ~IOutput().
};

enum class Color : std::uint8_t { Reset, Red, Green, Yellow, Blue, Magenta, Cyan, Bold };

struct Hex {
    std::uint64_t value{0U};
    std::uint8_t minDigits{0U};
};

class OutputWriter {
public:
    explicit OutputWriter(IOutput& sink, bool colorEnabled = true) noexcept;

    void write(std::string_view text) noexcept;
    void putChar(char c) noexcept;
    void newline() noexcept;
    void flush() noexcept;

    void writeUnsigned(std::uint64_t value) noexcept;
    void writeSigned(std::int64_t value) noexcept;
    void writeHex(std::uint64_t value, std::uint8_t minDigits = 0U) noexcept;
    void writeBinary(std::uint64_t value) noexcept;
    void writeFloat(double value, std::uint8_t decimals = 3U) noexcept;
    void writeBool(bool value) noexcept;
    void writeIPv4(const IPv4Addr& addr) noexcept;
    void writeMac(const MacAddress& mac) noexcept;
    void writeHexBytes(std::span<const std::uint8_t> bytes, std::string_view separator = {}) noexcept;

    void setColor(Color color) noexcept;
    void setColorEnabled(bool enabled) noexcept;
    [[nodiscard]] bool colorEnabled() const noexcept;

    template <typename T>
    OutputWriter& operator<<(const T& value) noexcept {
        writeValue(value);
        return *this;
    }

    template <typename... Ts>
    void print(const Ts&... values) noexcept {
        // cppcheck does not model fold-expressions: it misses the read of self below.
        // cppcheck-suppress unreadVariable
        OutputWriter* const self = this;
        static_cast<void>((*self << ... << values));
    }

    template <typename... Ts>
    void println(const Ts&... values) noexcept {
        print(values...);
        newline();
    }

private:
    // Writes a char[N] array (a literal or a fixed text field) up to its first NUL.
    // Non-template on purpose: each extra literal printed must cost a call, not
    // another copy of the NUL scan (Phase 4 Flash squeeze).
    void writeText(const char* text, std::size_t length) noexcept;

    template <typename T>
    void writeValue(const T& value) noexcept {
        if constexpr (std::is_same_v<T, bool>) {
            writeBool(value);
        } else if constexpr (std::is_same_v<T, char>) {
            putChar(value);
        } else if constexpr (std::is_array_v<T>) {
            // char[N]: a literal or a fixed text field. One shared (non-template) writer,
            // so each additional literal printed costs a call, not another copy of the
            // NUL-scan (Flash squeeze, Phase 4: 6-7 per-TU writeValue<char[N]> copies).
            writeText(std::data(value), std::size(value));
        } else if constexpr (std::is_convertible_v<const T&, std::string_view>) {
            write(std::string_view{value});
        } else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
            writeSigned(static_cast<std::int64_t>(value));
        } else if constexpr (std::is_integral_v<T>) {
            writeUnsigned(static_cast<std::uint64_t>(value));
        } else if constexpr (std::is_floating_point_v<T>) {
            writeFloat(static_cast<double>(value));
        } else if constexpr (std::is_same_v<T, Hex>) {
            writeHex(value.value, value.minDigits);
        } else if constexpr (std::is_same_v<T, IPv4Addr>) {
            writeIPv4(value);
        } else if constexpr (std::is_same_v<T, MacAddress>) {
            writeMac(value);
        } else {
            static_assert(std::is_same_v<T, Color>, "OutputWriter: unsupported value type");
            setColor(value);
        }
    }

    struct DigitFormat {
        std::uint8_t radix{10U};
        std::uint8_t minDigits{0U};
    };

    void writeDigits(std::uint64_t value, DigitFormat format) noexcept;

    IOutput* sink_;
    bool colorEnabled_;
};

}  // namespace ConsoleCore

#endif  // CONSOLECORE_OUTPUT_H
