// expect-error: Cmd: handler arity must match Args(...)
#include <cstdint>

#include "ConsoleCore/Command.h"

constexpr auto kCmd = ConsoleCore::Cmd("p", "...", ConsoleCore::Args(ConsoleCore::Int<std::uint16_t>("p")), [] {});

int main() { return static_cast<int>(kCmd.name().size()); }
