// expect-error: bind_error_null_field
#include <cstdint>

#include "ConsoleCore/Command.h"

constexpr auto kBind =
    ConsoleCore::Bind("port", "...", static_cast<std::uint16_t*>(nullptr), ConsoleCore::Int<std::uint16_t>("port"));

int main() { return static_cast<int>(kBind.name().size()); }
