// expect-error: Group/CommandSet: all member handlers and bindings must use one context class
#include "ConsoleCore/Command.h"

struct Motor {
    void stop() noexcept {}
};

struct Pump {
    void prime() noexcept {}
};

constexpr auto kCli = ConsoleCore::CommandSet(ConsoleCore::Cmd("stop", "Stop", ConsoleCore::Args(), &Motor::stop),
                                              ConsoleCore::Cmd("prime", "Prime", ConsoleCore::Args(), &Pump::prime));

int main() { return 0; }
