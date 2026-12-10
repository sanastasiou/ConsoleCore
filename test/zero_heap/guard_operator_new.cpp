// See guard_malloc.cpp. Replaces the global allocation functions with poisoned
// definitions: a reference to operator new / new[] from any object pulls this
// member in and the link fails on consolecore_zero_heap_violation_operator_new.
// (A replaceable global operator new cannot be '= delete'd: it is implicitly
// declared in every translation unit, so poisoning is done at link time.)
#include <cstddef>
#include <new>

extern "C" void* consolecore_zero_heap_violation_operator_new(std::size_t size);

void* operator new(std::size_t size) { return consolecore_zero_heap_violation_operator_new(size); }

void* operator new[](std::size_t size) { return consolecore_zero_heap_violation_operator_new(size); }

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept {
    return consolecore_zero_heap_violation_operator_new(size);
}

void* operator new[](std::size_t size, const std::nothrow_t& /*tag*/) noexcept {
    return consolecore_zero_heap_violation_operator_new(size);
}
