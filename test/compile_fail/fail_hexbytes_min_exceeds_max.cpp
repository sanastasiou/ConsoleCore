// expect-error: validator_error_min_len_exceeds_max_len
#include "ConsoleCore/Validators.h"

constexpr auto kData = ConsoleCore::HexBytes<8U>("data").len(4, 2);

int main() { return static_cast<int>(kData.name().size()); }
