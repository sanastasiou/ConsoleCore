// expect-error: deleted
// A FunctionRef must not view a temporary functor: it would dangle after this line.
#include "ConsoleCore/Callback.h"

struct Adder {
    int amount;
    int operator()(int value) const noexcept { return value + amount; }
};

int main() {
    const ConsoleCore::FunctionRef<int(int)> ref{Adder{2}};
    return ref(1);
}
