// expect-error: StaticCallback: capture must be trivially
#include "ConsoleCore/Callback.h"

struct Tracked {
    Tracked() = default;
    Tracked(const Tracked& /*other*/) noexcept {}
    int value{1};
};

int main() {
    const Tracked tracked{};
    const ConsoleCore::StaticCallback<int(), 16U> cb{[tracked]() noexcept { return tracked.value; }};
    return cb();
}
