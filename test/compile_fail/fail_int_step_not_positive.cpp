// expect-error: validator_error_step_not_positive
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kRpm = ConsoleCore::Int<std::int32_t>("rpm").step(-50);

int main() { return static_cast<int>(kRpm.name().size()); }
