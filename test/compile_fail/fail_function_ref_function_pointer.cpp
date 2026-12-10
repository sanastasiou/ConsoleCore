// expect-error: deleted
// A FunctionRef must not view a function-pointer prvalue (&fn): use bind<&fn>().
#include "ConsoleCore/Callback.h"

int triple(int value) noexcept { return value * 3; }

int main() {
    const ConsoleCore::FunctionRef<int(int)> ref{&triple};
    return ref(1);
}
