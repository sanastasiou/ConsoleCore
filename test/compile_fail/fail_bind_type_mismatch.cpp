// expect-error: Bind: field type must exactly match
#include <cstdint>

#include "ConsoleCore/Command.h"

std::uint32_t gTimeout = 0U;

constexpr auto kBind = ConsoleCore::Bind("t", "...", &gTimeout, ConsoleCore::Int<std::uint16_t>("t"));

int main() { return static_cast<int>(kBind.name().size()); }
