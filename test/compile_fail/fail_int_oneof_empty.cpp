// expect-error: oneOf: needs at least one value
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kPin = ConsoleCore::Int<std::uint8_t>("pin").oneOf();

int main() { return static_cast<int>(kPin.name().size()); }
