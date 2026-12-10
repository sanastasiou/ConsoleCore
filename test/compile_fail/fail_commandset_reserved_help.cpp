// expect-error: commandset_error_reserved_help
#include "ConsoleCore/Command.h"

constexpr auto kCli = ConsoleCore::CommandSet(ConsoleCore::Cmd("help", "shadowed", ConsoleCore::Args(), [] {}));

int main() { return 0; }
