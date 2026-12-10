// expect-error: validator_error_null_parse_function
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kDuty = ConsoleCore::Custom<std::uint8_t>("duty", nullptr, nullptr, "0..100%");

int main() { return static_cast<int>(kDuty.name().size()); }
