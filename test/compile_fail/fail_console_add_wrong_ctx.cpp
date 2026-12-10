// expect-error: Console::add: the context must be a non-const object
#include "ConsoleCore/Console.h"

struct Motor {
    int rpm{0};
    void stop() noexcept { rpm = 0; }
};
struct Unrelated {
    int other{0};
};

constexpr auto kDevSet = ConsoleCore::CommandSet(ConsoleCore::Cmd("stop", "Stop", ConsoleCore::Args(), &Motor::stop));

int main() {
    ConsoleCore::Console<ConsoleCore::FullConfig> console;
    Unrelated unrelated;
    return console.add(kDevSet, unrelated) ? 0 : 1;
}
