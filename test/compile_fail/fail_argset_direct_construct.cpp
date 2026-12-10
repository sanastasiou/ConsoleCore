// expect-error: private
#include <cstdint>

#include "ConsoleCore/Command.h"

constexpr auto kArgs = ConsoleCore::ArgSet{ConsoleCore::Variadic("rest"), ConsoleCore::Int<std::int32_t>("n")};

int main() { return static_cast<int>(sizeof(kArgs)); }
