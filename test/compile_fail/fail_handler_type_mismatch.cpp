// expect-error: Cmd: handler parameter types must exactly match
#include <cstdint>

#include "ConsoleCore/Command.h"

// uint8_t would silently narrow a uint16_t port: rejected.
constexpr auto kCmd =
    ConsoleCore::Cmd("p", "...", ConsoleCore::Args(ConsoleCore::Int<std::uint16_t>("p")), [](std::uint8_t /*p*/) {});

int main() { return static_cast<int>(kCmd.name().size()); }
