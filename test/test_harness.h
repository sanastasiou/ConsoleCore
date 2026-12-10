#ifndef CONSOLECORE_TEST_HARNESS_H
#define CONSOLECORE_TEST_HARNESS_H

#include <array>
#include <cstddef>
#include <string_view>

#include "ConsoleCore/Output.h"

namespace harness {

using TestFn = void (*)();

bool registerTest(const char* name, TestFn fn) noexcept;
void check(bool ok, const char* expr, const char* file, int line) noexcept;

// IOutput that records everything; overrides only write() so the base
// putChar()/flush() defaults are exercised through it.
class RecordingOutput final : public ConsoleCore::IOutput {
public:
    void write(std::string_view data) noexcept override {
        for (const char c : data) {
            if (length_ < buffer_.size()) {
                buffer_[length_] = c;
                ++length_;
            }
        }
        ++writes_;
    }

    [[nodiscard]] std::string_view text() const noexcept { return std::string_view{buffer_.data(), length_}; }
    [[nodiscard]] std::size_t writes() const noexcept { return writes_; }
    void clear() noexcept {
        length_ = 0U;
        writes_ = 0U;
    }

private:
    std::array<char, 1024U> buffer_{};
    std::size_t length_{0U};
    std::size_t writes_{0U};
};

}  // namespace harness

#define CC_CONCAT_INNER(a, b) a##b
#define CC_CONCAT(a, b) CC_CONCAT_INNER(a, b)

#define TEST_CASE(fn)                                                                                \
    static void fn();                                                                                \
    [[maybe_unused]] static const bool CC_CONCAT(registered_, fn) = harness::registerTest(#fn, &fn); \
    static void fn()

#define CHECK(...) harness::check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)

#endif  // CONSOLECORE_TEST_HARNESS_H
