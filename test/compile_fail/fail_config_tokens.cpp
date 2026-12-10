// expect-error: config_error_maxTokens_below_2
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad = ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxTokens = 1U});

int main() { return kBad.maxTokens; }
