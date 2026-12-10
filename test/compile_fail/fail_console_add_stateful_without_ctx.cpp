// expect-error: Console::add: this entry has a member handler
#include "ConsoleCore/Console.h"

struct Motor {
    int rpm{0};
    void stop() noexcept { rpm = 0; }
};

constexpr auto kDevSet = ConsoleCore::CommandSet(ConsoleCore::Cmd("stop", "Stop", ConsoleCore::Args(), &Motor::stop));

int main() {
    ConsoleCore::Console<ConsoleCore::FullConfig> console;
    return console.add(kDevSet) ? 0 : 1;
}
