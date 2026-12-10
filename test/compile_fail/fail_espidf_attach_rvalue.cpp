// expect-error: deleted
#include "ConsoleCore.h"
#include "ConsoleCore/EspIdfUart.h"

int main() {
    ConsoleCore::Console<ConsoleCore::FullConfig> console;
    // A temporary adapter would dangle: the Console stores a pointer.
    ConsoleCore::attach(console, ConsoleCore::EspIdfUartAdapter{UART_NUM_0});
    return 0;
}
