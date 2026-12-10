// expect-error: args_error_duplicate_name
#include "ConsoleCore/Command.h"

constexpr auto kArgs = ConsoleCore::Args(ConsoleCore::Int<int>("x"), ConsoleCore::Int<int>("x"));

int main() { return 0; }
