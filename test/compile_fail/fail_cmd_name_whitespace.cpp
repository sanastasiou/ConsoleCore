// expect-error: name_error_whitespace
#include "ConsoleCore/Command.h"

constexpr auto kCmd = ConsoleCore::Cmd("bad name", "...", ConsoleCore::Args(), [] {});

int main() { return static_cast<int>(kCmd.name().size()); }
