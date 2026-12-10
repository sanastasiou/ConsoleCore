#include <array>
#include <cstdio>

#include "test_harness.h"

namespace harness {

namespace {

struct Registered {
    const char* name;
    TestFn fn;
};

std::array<Registered, 256U> gTests{};
std::size_t gCount{0U};
int gFailures{0};

}  // namespace

bool registerTest(const char* name, TestFn fn) noexcept {
    if (gCount < gTests.size()) {
        gTests[gCount] = Registered{name, fn};
        ++gCount;
        return true;
    }
    std::fputs("test registry full\n", stderr);
    return false;
}

void check(bool ok, const char* expr, const char* file, int line) noexcept {
    if (!ok) {
        ++gFailures;
        std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", file, line, expr);
    }
}

}  // namespace harness

int main() {
    for (std::size_t i = 0U; i < harness::gCount; ++i) {
        const int before = harness::gFailures;
        harness::gTests[i].fn();
        std::printf("[%s] %s\n", (harness::gFailures == before) ? "PASS" : "FAIL", harness::gTests[i].name);
    }
    std::printf("unit tests: %zu run, %d failed checks\n", harness::gCount, harness::gFailures);
    return (harness::gFailures == 0) ? 0 : 1;
}
