// expect-error: validator_error_max_bytes_exceeds_capacity
#include "ConsoleCore/Validators.h"

constexpr auto kData = ConsoleCore::HexBytes<8U>("data").len(1, 9);

int main() { return static_cast<int>(kData.name().size()); }
