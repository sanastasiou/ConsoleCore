// positive control: wide frame needs maxLineLength + 4 (255 + 4 = 259)
#include "ConsoleCore/Config.h"

constexpr ConsoleCore::ConsoleConfig kOk =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxLineLength = 255U, .historyBytes = 259U});

int main() { return kOk.historyBytes; }
