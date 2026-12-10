// expect-error: config_error_maxCommands_is_zero
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad = ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxCommands = 0U});

int main() { return kBad.maxCommands; }
