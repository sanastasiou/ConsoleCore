// expect-error: config_error_historyBytes_below_maxLineLength_plus_2
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxLineLength = 128U, .historyBytes = 129U});

int main() { return kBad.historyBytes; }
