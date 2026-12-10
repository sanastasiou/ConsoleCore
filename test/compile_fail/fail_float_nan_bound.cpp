// expect-error: validator_error_nan_bound
#include <limits>

#include "ConsoleCore/Validators.h"

constexpr auto kRatio = ConsoleCore::Float<double>("ratio").range(0.0, std::numeric_limits<double>::quiet_NaN());

int main() { return static_cast<int>(kRatio.name().size()); }
