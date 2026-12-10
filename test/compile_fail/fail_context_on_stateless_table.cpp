// expect-error: CommandSet::dispatch: no member handler or binding needs a context
#include "ConsoleCore/Command.h"

struct Motor {
    int rpm{0};
};

constexpr auto kCli = ConsoleCore::CommandSet(ConsoleCore::Cmd("ping", "Ping", ConsoleCore::Args(), [] {}));

class NullOutput final : public ConsoleCore::IOutput {
public:
    void write(std::string_view /*data*/) noexcept override {}
};

int main() {
    NullOutput sink;
    ConsoleCore::OutputWriter out{sink};
    Motor motor;
    return static_cast<int>(kCli.dispatch("ping", out, motor));
}
