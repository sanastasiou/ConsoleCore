// expect-error: args_error_optional_before_required_variadic
#include "ConsoleCore/Command.h"

// An omitted b would leave the variadic without its one required value.
constexpr auto kArgs = ConsoleCore::Args(ConsoleCore::Int<int>("a"), ConsoleCore::Opt(ConsoleCore::Int<int>("b")),
                                         ConsoleCore::Variadic("rest").minCount(1));

int main() { return 0; }
