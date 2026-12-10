// expect-error: config_error_maxBytesPerPoll_is_zero
#include "ConsoleCore/Console.h"

constexpr ConsoleCore::ConsoleConfig kBad{.maxBytesPerPoll = 0U};

int main() { return ConsoleCore::Console<kBad>::kConfig.maxBytesPerPoll; }
