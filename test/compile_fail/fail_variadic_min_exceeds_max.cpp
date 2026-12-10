// expect-error: validator_error_min_count_exceeds_max_count
#include "ConsoleCore/Validators.h"

constexpr auto kRest = ConsoleCore::Variadic("rest").minCount(3).maxCount(2);

int main() { return static_cast<int>(kRest.name().size()); }
