// expect-error: enum_error_duplicate_value
#include <cstdint>

#include "ConsoleCore/Enum.h"

enum class Level : std::uint8_t { Low, High };

constexpr auto kMap = ConsoleCore::makeEnumMap<Level>({{Level::Low, "low"}, {Level::Low, "lo"}});

int main() { return static_cast<int>(kMap.size()); }
