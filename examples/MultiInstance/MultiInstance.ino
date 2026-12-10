// MultiInstance: two independent consoles running side by side (Serial + Serial1),
// proving ConsoleCore keeps no shared static mutable state. Both consoles add the
// same compile-time command tree, but each binds it to its OWN Instance object, so
// `boot 1` on one never touches the other. Serial1 exists on esp32dev, esp32c3 and
// esp32s3 (unlike Serial2, which esp32c3 lacks).
#include <Arduino.h>

#include <ConsoleCore.h>
#include <ConsoleCore/ArduinoStream.h>

#include <cstdint>

namespace {

using namespace ConsoleCore;

struct Instance {
    std::uint32_t bootCount = 0U;
    std::uint32_t errors = 0U;
};

Instance gUsb{};
Instance gAux{};

constexpr auto kCli = CommandSet(
    Cmd("status", "Show this console is alive", Args(), [](OutputWriter& o) { o.println("console up"); }),
    Bind("boot", "Boot count", &Instance::bootCount, Int<std::uint32_t>("n")),
    Bind("errors", "Error count", &Instance::errors, Int<std::uint32_t>("n")));

ArduinoStreamAdapter usbIo{Serial};
ArduinoStreamAdapter auxIo{Serial1};
Console<FullConfig> usbConsole{">"};
Console<FullConfig> auxConsole{"#"};

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial1.begin(9600);
    attach(usbConsole, usbIo);
    attach(auxConsole, auxIo);
    usbConsole.add(kCli, gUsb);
    auxConsole.add(kCli, gAux);
    usbConsole.printPrompt();
    auxConsole.printPrompt();
}

void loop() {
    static_cast<void>(usbConsole.poll());
    static_cast<void>(auxConsole.poll());
}
