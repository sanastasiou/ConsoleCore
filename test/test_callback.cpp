#include "ConsoleCore/Callback.h"
#include "test_harness.h"

using ConsoleCore::FunctionRef;
using ConsoleCore::StaticCallback;

namespace {

using IntCallback = StaticCallback<int(int), 16U>;
using VoidCallback = StaticCallback<void(int&), 0U>;

int triple(int value) noexcept { return value * 3; }

void bump(int& value) noexcept { value += 100; }

struct Adder {
    int amount;
    int operator()(int value) const noexcept { return value + amount; }
};

}  // namespace

TEST_CASE(callback_empty_returns_value_initialised_result) {
    const IntCallback empty{};
    CHECK(!empty);
    CHECK(empty(7) == 0);

    const VoidCallback emptyVoid{};
    int value = 1;
    emptyVoid(value);
    CHECK(!emptyVoid);
    CHECK(value == 1);
}

TEST_CASE(callback_stores_capture_inline) {
    int offset = 40;
    const IntCallback add{[offset](int value) noexcept { return value + offset; }};
    CHECK(static_cast<bool>(add));
    CHECK(add(2) == 42);

    const IntCallback copy = add;
    CHECK(copy(-40) == 0);

    const IntCallback functor{Adder{5}};
    CHECK(functor(1) == 6);
}

TEST_CASE(callback_stateless_needs_no_storage) {
    const IntCallback square{[](int value) noexcept { return value * value; }};
    CHECK(square(9) == 81);

    const VoidCallback inc{[](int& value) noexcept { ++value; }};
    int value = 1;
    inc(value);
    CHECK(static_cast<bool>(inc));
    CHECK(value == 2);
}

TEST_CASE(callback_binds_function_pointer_without_storage) {
    const IntCallback bound = IntCallback::bind<&triple>();
    CHECK(static_cast<bool>(bound));
    CHECK(bound(5) == 15);

    const VoidCallback boundVoid = VoidCallback::bind<&bump>();
    int value = 1;
    boundVoid(value);
    CHECK(value == 101);
}

TEST_CASE(function_ref_views_callable) {
    int base = 10;
    const auto lambda = [base](int value) noexcept { return base - value; };
    const FunctionRef<int(int)> ref{lambda};
    CHECK(ref(3) == 7);

    const Adder adder{2};
    const FunctionRef<int(int)> functorRef{adder};
    CHECK(functorRef(2) == 4);
}

TEST_CASE(function_ref_binds_free_function) {
    constexpr FunctionRef<int(int)> bound = FunctionRef<int(int)>::bind<&triple>();
    CHECK(bound(4) == 12);

    const FunctionRef<void(int&)> boundVoid = FunctionRef<void(int&)>::bind<&bump>();
    int value = 1;
    boundVoid(value);
    CHECK(value == 101);
}

TEST_CASE(function_ref_copies_from_const_rvalue) {
    const auto lambda = [](int value) noexcept { return value + 1; };
    const FunctionRef<int(int)> ref{lambda};
    const FunctionRef<int(int)> copy{static_cast<const FunctionRef<int(int)>&&>(ref)};
    CHECK(copy(1) == 2);
}

// InlineBytes == 0 stores nothing: the callback is exactly one invoker pointer.
static_assert(sizeof(StaticCallback<void(), 0U>) == sizeof(void (*)(const void*)));
static_assert(sizeof(VoidCallback) == sizeof(void (*)(const void*, int&)));
