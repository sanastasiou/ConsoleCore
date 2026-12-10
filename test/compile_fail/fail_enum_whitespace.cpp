// expect-error: enum_error_whitespace_in_name
#include <cstdint>

#include "ConsoleCore/Enum.h"

enum class Level : std::uint8_t { Low, High };

constexpr auto kMap = ConsoleCore::makeEnumMap<Level>({{Level::Low, "low"}, {Level::High, "very high"}});

int main() { return static_cast<int>(kMap.size()); }
