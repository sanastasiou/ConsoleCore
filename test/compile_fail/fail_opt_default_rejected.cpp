// expect-error: validator_error_default_rejected
#include <cstdint>

#include "ConsoleCore/Validators.h"

constexpr auto kPort = ConsoleCore::Opt(ConsoleCore::Int<std::uint16_t>("p").range(1, 65535)).defaulted(0);

int main() { return static_cast<int>(kPort.name().size()); }
