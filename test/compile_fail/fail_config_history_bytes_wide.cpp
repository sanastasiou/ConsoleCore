// expect-error: config_error_historyBytes_below_maxLineLength_plus_4
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxLineLength = 255U, .historyBytes = 258U});

int main() { return kBad.historyBytes; }
