// expect-error: Args: Opt(...) cannot precede a required argument
#include "ConsoleCore/Command.h"

constexpr auto kArgs = ConsoleCore::Args(ConsoleCore::Opt(ConsoleCore::Int<int>("a")), ConsoleCore::Int<int>("b"));

int main() { return 0; }
