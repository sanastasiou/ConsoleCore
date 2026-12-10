// Link-time zero-heap guard, linked as a static archive AFTER the code under test
// and BEFORE the C++ runtime. Each member is pulled in only when some object
// references the symbol it defines (malloc & co. via -Wl,--wrap=..., operator new
// directly). Every member references an undefined symbol, so pulling one in makes
// the link fail with the violation named in the error. No reference, no member,
// a clean link: that is the proof.
#include <cstddef>

extern "C" void* consolecore_zero_heap_violation_malloc(std::size_t size);

extern "C" void* __wrap_malloc(std::size_t size) { return consolecore_zero_heap_violation_malloc(size); }
