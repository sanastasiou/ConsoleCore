// expect-error: deleted
#include "ConsoleCore.h"
#include "ConsoleCore/ArduinoStream.h"

int main() {
    Stream serial;
    ConsoleCore::Console<ConsoleCore::FullConfig> console;
    // A temporary adapter would dangle: the Console stores a pointer.
    ConsoleCore::attach(console, ConsoleCore::ArduinoStreamAdapter{serial});
    return 0;
}
