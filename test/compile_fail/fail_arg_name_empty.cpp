// expect-error: name_error_empty
#include "ConsoleCore/Validators.h"

constexpr auto kArg = ConsoleCore::Int<int>("");

int main() { return static_cast<int>(kArg.name().size()); }
