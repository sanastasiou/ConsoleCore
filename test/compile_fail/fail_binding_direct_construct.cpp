// expect-error: private
#include <cstdint>

#include "ConsoleCore/Command.h"

// The checked factories are the only public way to build a Binding: a direct one skips the
// null-field and string-capacity checks Bind() performs.
constexpr auto kBind =
    ConsoleCore::Binding<std::uint16_t*, ConsoleCore::IntArg<std::uint16_t>, ConsoleCore::detail::NoChange>{
        "port", "...", nullptr, ConsoleCore::Int<std::uint16_t>("port"), ConsoleCore::detail::NoChange{}};

int main() { return static_cast<int>(kBind.name().size()); }
