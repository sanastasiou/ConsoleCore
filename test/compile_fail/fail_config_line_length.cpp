// expect-error: config_error_maxLineLength_below_16
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxLineLength = 8U});

int main() { return kBad.maxLineLength; }
