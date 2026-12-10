// MinimalConsole: the leanest ConsoleCore console. Console<MinimalConfig> drops the
// line editor, the history ring, Tab completion and colour, and ArduinoStreamAdapter
// binds it to Arduino Serial in one line. Two commands: status and led.
#include <Arduino.h>

#include <ConsoleCore.h>
#include <ConsoleCore/ArduinoStream.h>

#include <cstdint>

namespace {

using namespace ConsoleCore;

constexpr auto kCli = CommandSet(
    Cmd("status", "Print status", Args(), [](OutputWriter& o) { o.println("status: ok"); }),
    Cmd("led", "Set LED percent", Args(Int<std::uint8_t>("pct").range(0, 100)),
        [](OutputWriter& o, std::uint8_t pct) { o.println("led ", pct, '%'); }));

ArduinoStreamAdapter serialIo{Serial};
Console<MinimalConfig> console{"> "};

}  // namespace

void setup() {
    Serial.begin(115200);
    attach(console, serialIo);
    console.add(kCli);
    console.printPrompt();
}

void loop() { static_cast<void>(console.poll()); }
