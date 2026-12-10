// expect-error: config_error_history_without_entries
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kBad =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.historyMaxEntries = 0U});

int main() { return kBad.historyMaxEntries; }
