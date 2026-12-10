// expect-error: config_error_maxBytesPerPoll_is_zero
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxBytesPerPoll = 0U});

int main() { return kBad.maxBytesPerPoll; }
