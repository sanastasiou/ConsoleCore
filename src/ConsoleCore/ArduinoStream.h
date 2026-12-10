#ifndef CONSOLECORE_ARDUINSTREAM_H
#define CONSOLECORE_ARDUINSTREAM_H

// Strictly opt-in Arduino adapter: ConsoleCore never includes this. Pull it in
// from an Arduino sketch to bind a Stream& (e.g. Serial) to a Console as both its
// IInput and IOutput, with no hand-rolled glue and no reinterpret_cast.
#include <Stream.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "Console.h"
#include "Output.h"

namespace ConsoleCore {

class ArduinoStreamAdapter final : public IInput, public IOutput {
public:
    explicit ArduinoStreamAdapter(Stream& stream) noexcept : stream_{&stream} {}
    // Forbid a dangling temporary Stream (its lifetime would end at the semicolon).
    explicit ArduinoStreamAdapter(Stream&&) = delete;

    ArduinoStreamAdapter(const ArduinoStreamAdapter&) = delete;
    ArduinoStreamAdapter& operator=(const ArduinoStreamAdapter&) = delete;
    ArduinoStreamAdapter(ArduinoStreamAdapter&&) = delete;
    ArduinoStreamAdapter& operator=(ArduinoStreamAdapter&&) = delete;

    [[nodiscard]] std::int16_t readByte() noexcept override {
        if (stream_->available() <= 0) {
            return -1;
        }
        const int byte = stream_->read();
        // Cast through uint8_t so 0x80..0xFF never sign-extends to a negative IInput byte.
        return (byte < 0) ? static_cast<std::int16_t>(-1) : static_cast<std::int16_t>(static_cast<std::uint8_t>(byte));
    }

    // Bounded retry loop (M4 carry-forward #1228), mirroring EspIdfUart.h: a Stream may
    // accept fewer bytes than asked (a full TX FIFO), so keep writing the remainder.
    // Zero is a stall and >= the request is a complete (or buggy, over-eager) driver:
    // both break, so the loop can never spin. std::string_view::substr keeps it free of
    // pointer arithmetic.
    void write(std::string_view data) noexcept override {
        std::size_t offset = 0U;
        while (offset < data.size()) {
            const std::string_view chunk = data.substr(offset);
            const std::size_t written = stream_->write(chunk.data(), chunk.size());
            if ((written == 0U) || (written >= chunk.size())) {
                break;
            }
            offset += written;
        }
    }

    void putChar(char c) noexcept override { static_cast<void>(stream_->write(static_cast<std::uint8_t>(c))); }

    void flush() noexcept override { stream_->flush(); }

    // Rule of five: the four copy/move members are deleted, so declare the destructor too.
    // Public + non-virtual is safe: the class is final, so it is never a polymorphic base,
    // and the adapter is used as a stack object or a global (never deleted through a pointer).
    ~ArduinoStreamAdapter() noexcept = default;

private:
    Stream* const stream_;
};

// Ergonomic 1-line attach: an lvalue adapter feeds and drains the same Console.
template <ConsoleConfig Cfg>
void attach(Console<Cfg>& console, ArduinoStreamAdapter& adapter) noexcept {
    console.attach(adapter, adapter);
}

// Rvalue adapter rejected: the Console stores a pointer, so a temporary would dangle.
template <ConsoleConfig Cfg>
void attach(Console<Cfg>&, ArduinoStreamAdapter&&) = delete;

}  // namespace ConsoleCore

#endif  // CONSOLECORE_ARDUINSTREAM_H
