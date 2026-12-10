// expect-error: validator_error_oneof_conflicts_with_rules
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kPort = ConsoleCore::Int<std::uint8_t>("x").oneOf(2U, 4U, 5U, 18U).range(3U, 10U);

int main() { return static_cast<int>(kPort.name().size()); }
