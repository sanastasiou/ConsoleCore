// positive control: lvalue ArduinoStreamAdapter and EspIdfUartAdapter bind via attach
#include "ConsoleCore.h"
#include "ConsoleCore/ArduinoStream.h"
#include "ConsoleCore/EspIdfUart.h"

int main() {
    Stream serial;
    ConsoleCore::ArduinoStreamAdapter arduinoIo{serial};
    ConsoleCore::Console<ConsoleCore::FullConfig> c1;
    ConsoleCore::attach(c1, arduinoIo);

    ConsoleCore::EspIdfUartAdapter uartIo{UART_NUM_0};
    ConsoleCore::Console<ConsoleCore::FullConfig> c2;
    ConsoleCore::attach(c2, uartIo);

    static_cast<void>(c1.poll());
    static_cast<void>(c2.poll());
    return 0;
}
