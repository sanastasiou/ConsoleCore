// ConsoleCore ESP-IDF example: a UART0-backed command console. It configures UART0,
// binds it to a Console<FullConfig> through the strictly-opt-in EspIdfUartAdapter,
// registers a couple of commands and polls the port. Kept free of FreeRTOS/esp_log so
// the same translation unit compiles against the minimal native <driver/uart.h> mock
// (see scripts/ci/cmake_and_idf_check.sh); a real build adds vTaskDelay to the loop.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <driver/uart.h>

#include "ConsoleCore.h"
#include "ConsoleCore/EspIdfUart.h"

namespace {

constexpr int kRxBufSize = 1024;

constexpr auto kCli =
    ConsoleCore::CommandSet(ConsoleCore::Cmd("status", "Print status", ConsoleCore::Args(),
                                             [](ConsoleCore::OutputWriter& o) { o.println("status: ok"); }),
                            ConsoleCore::Cmd("echo", "Echo the rest", ConsoleCore::Args(ConsoleCore::Variadic("words")),
                                             [](ConsoleCore::OutputWriter& o, std::span<const std::string_view> words) {
                                                 for (std::size_t i = 0U; i < words.size(); ++i) {
                                                     if (i != 0U) {
                                                         o.putChar(' ');
                                                     }
                                                     o.write(words[i]);
                                                 }
                                                 o.newline();
                                             }));

}  // namespace

extern "C" void app_main(void) {
    static const uart_config_t uartConfig = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .rx_flow_ctrl_thresh = 0,
        .source_clk = UART_SCLK_DEFAULT,
    };
    static_cast<void>(uart_param_config(UART_NUM_0, &uartConfig));
    static_cast<void>(uart_driver_install(UART_NUM_0, kRxBufSize, 0, 0, nullptr, 0));

    ConsoleCore::EspIdfUartAdapter uart{UART_NUM_0};
    ConsoleCore::Console<ConsoleCore::FullConfig> console{"> "};
    ConsoleCore::attach(console, uart);
    static_cast<void>(console.add(kCli));
    console.printPrompt();

    // Real deployments add a vTaskDelay here; the example busy-polls so it also
    // compiles against the header-only native UART mock.
    for (;;) {
        static_cast<void>(console.poll());
    }
}
