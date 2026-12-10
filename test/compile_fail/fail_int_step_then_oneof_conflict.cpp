// expect-error: validator_error_oneof_conflicts_with_rules
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kSlot = ConsoleCore::Int<std::uint8_t>("x").step(2U).oneOf(1U, 2U);

int main() { return static_cast<int>(kSlot.name().size()); }
