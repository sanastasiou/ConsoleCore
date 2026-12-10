#ifndef CONSOLECORE_CALLBACK_H
#define CONSOLECORE_CALLBACK_H

#include <array>
#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace ConsoleCore {

namespace detail {

// Invoker for a free function bound at compile time (StaticCallback::bind and
// FunctionRef::bind): the storage / object slot is unused.
template <auto Function, typename R, typename... Args>
R invokeFunction(const void* /*unused*/, Args... args) noexcept {
    return Function(static_cast<Args&&>(args)...);
}

// In-object storage of a StaticCallback; InlineBytes == 0 stores nothing, so a
// stateless / bound-function callback is exactly one invoker pointer.
template <std::size_t Bytes>
struct CallbackStorage {
    [[nodiscard]] void* data() noexcept { return bytes.data(); }
    [[nodiscard]] const void* data() const noexcept { return bytes.data(); }

    alignas(std::max_align_t) std::array<std::byte, Bytes> bytes{};
};

template <>
struct CallbackStorage<0U> {
    [[nodiscard]] static constexpr void* data() noexcept { return nullptr; }
};

}  // namespace detail

template <typename Sig, std::size_t InlineBytes = 16U>
class StaticCallback;

// Owning, zero-heap callable with InlineBytes of in-object storage. A capture
// that does not fit is a compile error, never a heap fallback. Stored callables
// must be trivially copyable and trivially destructible, so copying a callback
// is a byte copy and there is nothing to destroy (no RTTI, no exceptions).
//
// Deviation (MISRA C++ placement-new / storage reuse): the callable lives in an
// aligned std::byte buffer created with std::construct_at and read back with
// std::launder. This file is the only place the library reuses raw storage.
template <typename R, typename... Args, std::size_t InlineBytes>
class StaticCallback<R(Args...), InlineBytes> {
public:
    constexpr StaticCallback() noexcept = default;

    template <typename F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, StaticCallback> &&
                 std::is_invocable_r_v<R, const std::remove_cvref_t<F>&, Args...>)
    explicit StaticCallback(F&& callable) noexcept {
        using Fn = std::remove_cvref_t<F>;
        if constexpr (std::is_empty_v<Fn> && std::is_default_constructible_v<Fn>) {
            invoker_ = &invokeEmpty<Fn>;
        } else {
            static_assert(sizeof(Fn) <= InlineBytes, "StaticCallback: capture exceeds InlineBytes");
            static_assert(alignof(Fn) <= alignof(std::max_align_t), "StaticCallback: capture is over-aligned");
            static_assert(std::is_trivially_copyable_v<Fn>, "StaticCallback: capture must be trivially copyable");
            static_assert(std::is_trivially_destructible_v<Fn>,
                          "StaticCallback: capture must be trivially destructible");
            void* const raw = storage_.data();
            static_cast<void>(std::construct_at(static_cast<Fn*>(raw), std::forward<F>(callable)));
            invoker_ = &invokeStored<Fn>;
        }
    }

    template <R (*Function)(Args...)>
    [[nodiscard]] static constexpr StaticCallback bind() noexcept {
        StaticCallback cb{};
        cb.invoker_ = &detail::invokeFunction<Function, R, Args...>;
        return cb;
    }

    R operator()(Args... args) const noexcept { return invoker_(storage_.data(), static_cast<Args&&>(args)...); }

    [[nodiscard]] explicit operator bool() const noexcept { return invoker_ != &invokeNothing; }

private:
    using Invoker = R (*)(const void*, Args...) noexcept;

    static R invokeNothing(const void* /*storage*/, Args... /*args*/) noexcept { return R(); }

    template <typename Fn>
    static R invokeEmpty(const void* /*storage*/, Args... args) noexcept {
        const Fn callable{};
        return callable(static_cast<Args&&>(args)...);
    }

    template <typename Fn>
    static R invokeStored(const void* storage, Args... args) noexcept {
        const Fn* const callable = std::launder(static_cast<const Fn*>(storage));
        return (*callable)(static_cast<Args&&>(args)...);
    }

    [[no_unique_address]] detail::CallbackStorage<InlineBytes> storage_{};
    Invoker invoker_{&invokeNothing};
};

template <typename Sig>
class FunctionRef;

// Non-owning view of a callable object; the referenced object must outlive it.
// Temporaries (a lambda/functor prvalue, &fn) are rejected at compile time: the
// view would dangle at the end of the full-expression. Bind free functions with
// FunctionRef::bind<&fn>().
template <typename R, typename... Args>
class FunctionRef<R(Args...)> {
public:
    template <typename F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, FunctionRef> && std::is_object_v<F> &&
                 std::is_invocable_r_v<R, const F&, Args...>)
    explicit FunctionRef(const F& callable) noexcept : object_{std::addressof(callable)}, invoker_{&invokeObject<F>} {}

    template <typename F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, FunctionRef>)
    FunctionRef(const F&&) = delete;

    template <R (*Function)(Args...)>
    [[nodiscard]] static constexpr FunctionRef bind() noexcept {
        return FunctionRef{nullptr, &detail::invokeFunction<Function, R, Args...>};
    }

    R operator()(Args... args) const noexcept { return invoker_(object_, static_cast<Args&&>(args)...); }

private:
    using Invoker = R (*)(const void*, Args...) noexcept;

    constexpr FunctionRef(const void* object, Invoker invoker) noexcept : object_{object}, invoker_{invoker} {}

    template <typename F>
    static R invokeObject(const void* object, Args... args) noexcept {
        const F* const callable = static_cast<const F*>(object);
        return (*callable)(static_cast<Args&&>(args)...);
    }

    const void* object_;
    Invoker invoker_;
};

}  // namespace ConsoleCore

#endif  // CONSOLECORE_CALLBACK_H
