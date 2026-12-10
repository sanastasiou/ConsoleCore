// expect-error: validator_error_oneof_value_out_of_range
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kPin = ConsoleCore::Int<std::uint8_t>("pin").oneOf(2, 300);

int main() { return static_cast<int>(kPin.name().size()); }
