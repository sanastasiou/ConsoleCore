// expect-error: validator_error_min_exceeds_max
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kPort = ConsoleCore::Int<std::uint16_t>("port").range(65535, 1);

int main() { return static_cast<int>(kPort.name().size()); }
