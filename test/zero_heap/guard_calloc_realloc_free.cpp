// See guard_malloc.cpp.
#include <cstddef>

extern "C" void* consolecore_zero_heap_violation_calloc(std::size_t count, std::size_t size);
extern "C" void* consolecore_zero_heap_violation_realloc(void* ptr, std::size_t size);
extern "C" void consolecore_zero_heap_violation_free(void* ptr);

extern "C" void* __wrap_calloc(std::size_t count, std::size_t size) {
    return consolecore_zero_heap_violation_calloc(count, size);
}

extern "C" void* __wrap_realloc(void* ptr, std::size_t size) {
    return consolecore_zero_heap_violation_realloc(ptr, size);
}

extern "C" void __wrap_free(void* ptr) { consolecore_zero_heap_violation_free(ptr); }
