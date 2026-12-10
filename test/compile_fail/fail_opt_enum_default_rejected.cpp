// expect-error: validator_error_default_rejected
#include <cstdint>

#include "ConsoleCore/Validators.h"

enum class Mode : std::uint8_t { Off, On };

template <>
struct ConsoleCore::EnumTraits<Mode> {
    static constexpr auto entries = makeEnumMap<Mode>({{Mode::Off, "off"}, {Mode::On, "on"}});
};

// 9 is no mapped Mode: the default could never be printed or typed.
constexpr auto kMode = ConsoleCore::Opt(ConsoleCore::Enum<Mode>("mode")).defaulted(static_cast<Mode>(9U));

int main() { return static_cast<int>(kMode.name().size()); }
