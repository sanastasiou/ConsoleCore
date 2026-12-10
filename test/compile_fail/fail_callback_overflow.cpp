// expect-error: StaticCallback: capture exceeds InlineBytes
#include <array>
#include <cstdint>

#include "ConsoleCore/Callback.h"

int main() {
    const std::array<std::uint64_t, 4U> big{};
    const ConsoleCore::StaticCallback<std::uint64_t(), 16U> cb{[big]() noexcept { return big[0]; }};
    return static_cast<int>(cb());
}
