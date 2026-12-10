// expect-error: deleted
#include "ConsoleCore/Console.h"

int main() {
    ConsoleCore::Console<ConsoleCore::FullConfig> console;
    return console.add(ConsoleCore::Cmd("ping", "Ping", ConsoleCore::Args(), [] {})) ? 0 : 1;
}
