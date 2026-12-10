// expect-error: commandset_error_duplicate_command
#include "ConsoleCore/Command.h"

constexpr auto kCli = ConsoleCore::CommandSet(ConsoleCore::Cmd("a", "1", ConsoleCore::Args(), [] {}),
                                              ConsoleCore::Cmd("a", "2", ConsoleCore::Args(), [] {}));

int main() { return 0; }
