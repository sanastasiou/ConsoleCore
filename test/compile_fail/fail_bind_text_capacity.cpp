// expect-error: bind_error_string_does_not_fit_field
#include "ConsoleCore/Command.h"

// NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
char gHost[8] = "node";

// maxLen 8 leaves no room for the NUL terminator in char[8].
constexpr auto kBind = ConsoleCore::Bind("host", "...", &gHost, ConsoleCore::Str("host").len(1, 8));

int main() { return static_cast<int>(kBind.name().size()); }
