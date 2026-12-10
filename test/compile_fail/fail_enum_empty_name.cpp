// expect-error: enum_error_empty_name
#include <cstdint>

#include "ConsoleCore/Enum.h"

enum class Level : std::uint8_t { Low, High };

constexpr auto kMap = ConsoleCore::makeEnumMap<Level>({{Level::Low, "low"}, {Level::High, ""}});

int main() { return static_cast<int>(kMap.size()); }
