// expect-error: group_error_duplicate_subcommand
#include "ConsoleCore/Command.h"

constexpr auto kGroup = ConsoleCore::Group("g", "d", ConsoleCore::Cmd("a", "1", ConsoleCore::Args(), [] {}),
                                           ConsoleCore::Cmd("a", "2", ConsoleCore::Args(), [] {}));

int main() { return static_cast<int>(kGroup.name().size()); }
