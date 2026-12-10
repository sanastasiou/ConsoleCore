// Negative-control probes: each one is a "library object" that allocates.
// scripts/ci/native_gcc_zero_heap.sh links each probe exactly like the library
// and requires the zero-heap gate to FAIL (link error + nm symbol ban).
#include <cstdlib>

#if defined(CONSOLECORE_PROBE_MALLOC)
extern "C" void* consolecore_probe_allocate(std::size_t size) { return std::malloc(size); }
#elif defined(CONSOLECORE_PROBE_NEW)
extern "C" void* consolecore_probe_allocate(std::size_t size) { return new char[size]; }
#else
#error "define CONSOLECORE_PROBE_MALLOC or CONSOLECORE_PROBE_NEW"
#endif
