#ifndef MOCK_DRIVER_UART_H
#define MOCK_DRIVER_UART_H

// Lightweight stand-in for ESP-IDF v5 <driver/uart.h> used to unit-test
// ConsoleCore/EspIdfUart.h natively (no ESP-IDF toolchain). It carries the types,
// named constants and the five UART calls the adapter and the ESP-IDF example touch,
// plus deterministic test hooks so every partial / error / stall branch is reachable.
// Kept strict-warning / cppcheck clean. Not the real driver: no FreeRTOS, no ISR.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

using uart_port_t = int;
using esp_err_t = int;
using TickType_t = std::uint32_t;

enum { UART_NUM_0 = 0, UART_NUM_1 = 1, UART_NUM_2 = 2 };

enum uart_data_bits_t { UART_DATA_8_BITS = 3 };
enum uart_parity_t { UART_PARITY_DISABLE = 0 };
enum uart_stop_bits_t { UART_STOP_BITS_1 = 1 };
enum uart_hw_flowcontrol_t { UART_HW_FLOWCTRL_DISABLE = 0 };
enum uart_sclk_t { UART_SCLK_DEFAULT = 0 };

inline constexpr esp_err_t ESP_OK = 0;
inline constexpr TickType_t portMAX_DELAY = 0xFFFFFFFFU;

struct uart_config_t {
    int baud_rate;
    uart_data_bits_t data_bits;
    uart_parity_t parity;
    uart_stop_bits_t stop_bits;
    uart_hw_flowcontrol_t flow_ctrl;
    std::uint8_t rx_flow_ctrl_thresh;
    uart_sclk_t source_clk;
};

namespace MockEspIdfUart {

// Shared hook state for the free UART stubs below (one UART under test per process).
struct State {
    int readReturn{0};        // value uart_read_bytes returns (0 empty, 1 ok, -1 error)
    std::uint8_t rxByte{0U};  // byte uart_read_bytes copies when readReturn == 1
    int writeResponses[8]{};  // scripted uart_write_bytes return values
    std::size_t writeScriptLen{0U};
    std::size_t writeCall{0U};
    std::uint8_t txLog[1024]{};  // reconstructs the bytes the adapter "sent"
    std::size_t txLen{0U};
    std::uint8_t rxQueue[128]{};  // bytes uart_read_bytes hands out, in order (end-to-end feed)
    std::size_t rxQueueLen{0U};
    std::size_t rxQueuePos{0U};
    TickType_t lastFlushTicks{0U};
    bool flushCalled{false};

    void queueRx(std::string_view bytes) noexcept {
        rxQueueLen = (bytes.size() < sizeof(rxQueue)) ? bytes.size() : sizeof(rxQueue);
        for (std::size_t i = 0U; i < rxQueueLen; ++i) {
            rxQueue[i] = static_cast<std::uint8_t>(bytes[i]);
        }
        rxQueuePos = 0U;
    }

    [[nodiscard]] std::string_view tx() const noexcept {
        return std::string_view{reinterpret_cast<const char*>(txLog), txLen};  // NOLINT: mock only
    }

    void reset() noexcept {
        readReturn = 0;
        rxByte = 0U;
        writeScriptLen = 0U;
        writeCall = 0U;
        txLen = 0U;
        rxQueueLen = 0U;
        rxQueuePos = 0U;
        lastFlushTicks = 0U;
        flushCalled = false;
    }
};

inline State g{};

}  // namespace MockEspIdfUart

inline esp_err_t uart_param_config(uart_port_t port, const uart_config_t* cfg) noexcept {
    static_cast<void>(port);
    static_cast<void>(cfg);
    return ESP_OK;
}

inline esp_err_t uart_driver_install(uart_port_t port, int rx_buffer_size, int tx_buffer_size, int queue_len,
                                     void** queue, int intr_alloc_flags) noexcept {
    static_cast<void>(port);
    static_cast<void>(rx_buffer_size);
    static_cast<void>(tx_buffer_size);
    static_cast<void>(queue_len);
    static_cast<void>(queue);
    static_cast<void>(intr_alloc_flags);
    return ESP_OK;
}

inline int uart_read_bytes(uart_port_t port, void* buf, std::uint32_t length, TickType_t ticks) noexcept {
    static_cast<void>(port);
    static_cast<void>(ticks);
    auto& g = MockEspIdfUart::g;
    if ((g.rxQueuePos < g.rxQueueLen) && (length >= 1U) && (buf != nullptr)) {
        static_cast<std::uint8_t*>(buf)[0] = g.rxQueue[g.rxQueuePos++];
        return 1;
    }
    if ((g.readReturn == 1) && (length >= 1U) && (buf != nullptr)) {
        static_cast<std::uint8_t*>(buf)[0] = g.rxByte;
    }
    return g.readReturn;
}

inline int uart_write_bytes(uart_port_t port, const void* src, std::size_t size) noexcept {
    static_cast<void>(port);
    auto& g = MockEspIdfUart::g;
    const int ret = (g.writeCall < g.writeScriptLen) ? g.writeResponses[g.writeCall] : static_cast<int>(size);
    ++g.writeCall;
    const int logged = (ret < 0) ? 0 : std::min(ret, static_cast<int>(size));
    const auto* bytes = static_cast<const std::uint8_t*>(src);
    for (int i = 0; (i < logged) && (g.txLen < sizeof(g.txLog)); ++i) {
        g.txLog[g.txLen++] = bytes[i];
    }
    return ret;
}

inline esp_err_t uart_wait_tx_done(uart_port_t port, TickType_t ticks) noexcept {
    static_cast<void>(port);
    MockEspIdfUart::g.lastFlushTicks = ticks;
    MockEspIdfUart::g.flushCalled = true;
    return ESP_OK;
}

#endif  // MOCK_DRIVER_UART_H
