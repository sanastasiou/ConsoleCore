#ifndef CONSOLECORE_ESPIDFUART_H
#define CONSOLECORE_ESPIDFUART_H

// Strictly opt-in ESP-IDF adapter: ConsoleCore never includes this. Pull it in from
// an IDF app to bind a configured UART port to a Console as both its IInput and
// IOutput. Uses std::string_view::substr for the partial-write loop, so no pointer
// arithmetic (clang-tidy cppcoreguidelines-pro-bounds-pointer-arithmetic stays clean).
#include <driver/uart.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "Console.h"
#include "Output.h"

namespace ConsoleCore {

class EspIdfUartAdapter final : public IInput, public IOutput {
public:
    explicit EspIdfUartAdapter(uart_port_t port, TickType_t flushTimeoutTicks = portMAX_DELAY) noexcept
        : port_{port}, flushTimeoutTicks_{flushTimeoutTicks} {}

    EspIdfUartAdapter(const EspIdfUartAdapter&) = delete;
    EspIdfUartAdapter& operator=(const EspIdfUartAdapter&) = delete;
    EspIdfUartAdapter(EspIdfUartAdapter&&) = delete;
    EspIdfUartAdapter& operator=(EspIdfUartAdapter&&) = delete;

    [[nodiscard]] std::int16_t readByte() noexcept override {
        std::uint8_t byte{0U};
        const int received = uart_read_bytes(port_, &byte, 1U, 0U);
        return (received == 1) ? static_cast<std::int16_t>(byte) : static_cast<std::int16_t>(-1);
    }

    void write(std::string_view data) noexcept override {
        std::size_t offset = 0U;
        while (offset < data.size()) {
            const std::string_view chunk = data.substr(offset);
            const int written = uart_write_bytes(port_, chunk.data(), chunk.size());
            if (written <= 0) {
                break;
            }
            const auto advance = static_cast<std::size_t>(written);
            if (advance >= chunk.size()) {
                break;
            }
            offset += advance;
        }
    }

    void putChar(char c) noexcept override { static_cast<void>(uart_write_bytes(port_, &c, 1U)); }

    void flush() noexcept override { static_cast<void>(uart_wait_tx_done(port_, flushTimeoutTicks_)); }

    // Rule of five: the four copy/move members are deleted, so declare the destructor too.
    // Public + non-virtual is safe: the class is final, so it is never a polymorphic base,
    // and the adapter is used as a stack object or a global (never deleted through a pointer).
    ~EspIdfUartAdapter() noexcept = default;

private:
    const uart_port_t port_;
    const TickType_t flushTimeoutTicks_;
};

// Ergonomic 1-line attach: an lvalue adapter feeds and drains the same Console.
template <ConsoleConfig Cfg>
void attach(Console<Cfg>& console, EspIdfUartAdapter& adapter) noexcept {
    console.attach(adapter, adapter);
}

// Rvalue adapter rejected: the Console stores a pointer, so a temporary would dangle.
template <ConsoleConfig Cfg>
void attach(Console<Cfg>&, EspIdfUartAdapter&&) = delete;

}  // namespace ConsoleCore

#endif  // CONSOLECORE_ESPIDFUART_H
