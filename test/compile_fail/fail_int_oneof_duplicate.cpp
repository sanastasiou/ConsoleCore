// expect-error: validator_error_oneof_duplicate
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kPin = ConsoleCore::Int<std::uint8_t>("pin").oneOf(2, 4, 2);

int main() { return static_cast<int>(kPin.name().size()); }
