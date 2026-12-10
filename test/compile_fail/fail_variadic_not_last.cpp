// expect-error: Args: Variadic(...) must be the last argument
#include "ConsoleCore/Command.h"

constexpr auto kArgs = ConsoleCore::Args(ConsoleCore::Variadic("rest"), ConsoleCore::Int<int>("x"));

int main() { return 0; }
