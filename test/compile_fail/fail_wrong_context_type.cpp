// expect-error: CommandSet::dispatch: the context must be a non-const object of (a class derived from) the handlers
#include "ConsoleCore/Command.h"

struct Motor {
    void stop() noexcept {}
};

struct Unrelated {
    int value{0};
};

constexpr auto kCli = ConsoleCore::CommandSet(ConsoleCore::Cmd("stop", "Stop", ConsoleCore::Args(), &Motor::stop));

class NullOutput final : public ConsoleCore::IOutput {
public:
    void write(std::string_view /*data*/) noexcept override {}
};

int main() {
    NullOutput sink;
    ConsoleCore::OutputWriter out{sink};
    Unrelated wrong;
    return static_cast<int>(kCli.dispatch("stop", out, wrong));
}
