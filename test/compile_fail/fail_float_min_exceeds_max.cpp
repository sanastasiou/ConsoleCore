// expect-error: validator_error_min_exceeds_max
#include "ConsoleCore/Validators.h"

constexpr auto kRatio = ConsoleCore::Float<float>("ratio").range(1.0F, 0.0F);

int main() { return static_cast<int>(kRatio.name().size()); }
