// fuzz_history_differential: interprets the fuzzer's byte stream as a sequence of
// History operations and replays each one against BOTH a real narrow-frame
// History<kNarrow> / wide-frame History<kWide> AND an independent std::deque oracle
// that mirrors the documented ring contract. Any divergence aborts the process.
// This file is test-only harness code: the oracle may use the heap (deque/string),
// unlike the zero-heap library under test.
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ConsoleCore.h"

using ConsoleCore::ConsoleConfig;
using ConsoleCore::History;

namespace {

// Narrow ring: 1-byte length framing (maxLineLength <= 254), tiny capacity so that
// push, eviction-on-count, eviction-on-bytes and wraparound all trigger quickly.
constexpr ConsoleConfig kNarrow = validateConfig(ConsoleConfig{
    .maxLineLength = 32U, .maxTokens = 4U, .maxCommands = 4U, .historyBytes = 64U, .historyMaxEntries = 8U});

// Wide ring: 2-byte length framing (maxLineLength > 254), enough room for payloads
// longer than 255 bytes (which a narrow ring rejects outright via maxPayload).
constexpr ConsoleConfig kWide = validateConfig(ConsoleConfig{
    .maxLineLength = 260U, .maxTokens = 4U, .maxCommands = 4U, .historyBytes = 640U, .historyMaxEntries = 8U});

[[noreturn]] void fail(const char* what) noexcept {
    __builtin_trap();
    (void)what;  // unreachable
}

// std::deque reference oracle mirroring detail::historyPush/Up/Down/Detach/Clear/ForEach.
template <ConsoleConfig Cfg>
class RefHistory {
public:
    static constexpr bool kWide = (Cfg.maxLineLength > 254U);
    static constexpr std::size_t kFrame = kWide ? 2U : 1U;
    static constexpr std::size_t kRingN = Cfg.historyBytes;
    static constexpr std::size_t kMaxPayload = kWide ? 65535U : 255U;
    static constexpr std::size_t kMaxEntries = Cfg.historyMaxEntries;

    bool push(std::string_view line) noexcept {
        navDepth_ = 0U;
        draft_.clear();
        if (isBlank(line)) {
            return false;
        }
        if constexpr (kMaxEntries == 0U || kRingN < (2U * kFrame + 1U)) {
            return false;
        }
        if (line.size() > kMaxPayload) {
            return false;
        }
        const std::size_t needed = line.size() + (2U * kFrame);
        if (needed > kRingN) {
            return false;
        }
        if ((!entries_.empty()) && (entries_.back() == line)) {
            return false;
        }
        while ((entries_.size() >= kMaxEntries) || ((used_ + needed) > kRingN)) {
            used_ -= (entries_.front().size() + (2U * kFrame));
            entries_.pop_front();
        }
        entries_.emplace_back(line);
        used_ += needed;
        return true;
    }

    bool navigateUp(std::string_view currentLine) noexcept {
        if (navDepth_ >= entries_.size()) {
            return false;
        }
        if (navDepth_ == 0U) {
            draft_.assign(currentLine.begin(), currentLine.end());
        }
        ++navDepth_;
        recall_ = entries_[entries_.size() - navDepth_];
        return true;
    }

    bool navigateDown() noexcept {
        if (navDepth_ == 0U) {
            return false;
        }
        --navDepth_;
        recall_ = (navDepth_ == 0U) ? draft_ : entries_[entries_.size() - navDepth_];
        return true;
    }

    void detach() noexcept { navDepth_ = 0U; }
    void clear() noexcept {
        entries_.clear();
        used_ = 0U;
        navDepth_ = 0U;
        draft_.clear();
    }

    std::vector<std::pair<std::size_t, std::string>> forEach() const {
        std::vector<std::pair<std::size_t, std::string>> out;
        for (std::size_t i = 0U; i < entries_.size(); ++i) {
            out.emplace_back(i + 1U, entries_[i]);
        }
        return out;
    }

    [[nodiscard]] std::size_t count() const noexcept { return entries_.size(); }
    [[nodiscard]] std::size_t usedBytes() const noexcept { return used_; }
    [[nodiscard]] std::size_t navDepth() const noexcept { return navDepth_; }
    [[nodiscard]] const std::string& recall() const noexcept { return recall_; }

private:
    [[nodiscard]] static constexpr bool isBlank(std::string_view line) noexcept {
        for (const char c : line) {
            if ((c != ' ') && (c != '\t')) {
                return false;
            }
        }
        return true;
    }

    std::deque<std::string> entries_;
    std::string draft_;
    std::string recall_;
    std::size_t used_{0U};
    std::size_t navDepth_{0U};
};

// Op codes decoded from the byte stream.
enum Op : std::uint8_t { kPush = 0U, kUp, kDown, kDetach, kClear, kForEach, kOpCount };

struct Reader {
    const std::uint8_t* data;
    std::size_t size;
    std::size_t pos{0U};
    [[nodiscard]] std::uint8_t byte() noexcept { return (pos < size) ? data[pos++] : 0U; }
    [[nodiscard]] std::string_view take(std::size_t n) noexcept {
        const std::size_t start = pos;
        if (pos + n > size) {
            n = (pos < size) ? (size - pos) : 0U;
        }
        pos += n;
        return std::string_view{reinterpret_cast<const char*>(data) + start, n};
    }
};

template <ConsoleConfig Cfg>
void drivePair(History<Cfg>& real, RefHistory<Cfg>& ref, std::array<char, 2048U>& outBuf, Reader& r) noexcept {
    const Op op = static_cast<Op>(r.byte() % static_cast<std::uint8_t>(kOpCount));
    switch (op) {
        case kPush: {
            const std::size_t len = static_cast<std::size_t>(r.byte() % 300U + 1U);
            const std::string_view line = r.take(len);
            if (real.push(line) != ref.push(line)) {
                fail("push");
            }
            break;
        }
        case kUp: {
            const std::size_t len = static_cast<std::size_t>(r.byte() % 20U);
            const std::string_view cur = r.take(len);
            std::size_t outLen = 0U;
            const bool realOk = real.navigateUp(cur, std::span<char>{outBuf}, outLen);
            const bool refOk = ref.navigateUp(cur);
            if (realOk != refOk) {
                fail("up-bool");
            }
            if (realOk) {
                const std::string_view recalled{outBuf.data(), outLen};
                if (recalled != ref.recall()) {
                    fail("up-bytes");
                }
            }
            break;
        }
        case kDown: {
            std::size_t outLen = 0U;
            const bool realOk = real.navigateDown(std::span<char>{outBuf}, outLen);
            const bool refOk = ref.navigateDown();
            if (realOk != refOk) {
                fail("down-bool");
            }
            if (realOk) {
                const std::string_view recalled{outBuf.data(), outLen};
                if (recalled != ref.recall()) {
                    fail("down-bytes");
                }
            }
            break;
        }
        case kDetach:
            real.detach();
            ref.detach();
            break;
        case kClear:
            real.clear();
            ref.clear();
            break;
        case kForEach: {
            std::vector<std::pair<std::size_t, std::string>> seen;
            auto collect = [&seen](std::size_t index, std::string_view entry) noexcept {
                seen.emplace_back(index, std::string{entry});
            };
            real.forEach(std::span<char>{outBuf},
                         ConsoleCore::FunctionRef<void(std::size_t, std::string_view)>{collect});
            const auto expected = ref.forEach();
            if (seen != expected) {
                fail("foreach");
            }
            break;
        }
        case kOpCount:
            break;
    }
    if ((real.count() != ref.count()) || (real.usedBytes() != ref.usedBytes()) ||
        (static_cast<std::size_t>(real.isNavigating() ? 1U : 0U) != (ref.navDepth() != 0U ? 1U : 0U))) {
        fail("post-op");
    }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    Reader r{data, size};
    // One persistent real/oracle pair per frame width, held across the ENTIRE op
    // stream. A fresh pair per op would run every op on an empty history, so
    // eviction (count + byte), wraparound, consecutive-duplicate dedup, Up/Down
    // navigation and draft save/restore would never be exercised.
    History<kNarrow> realNarrow;
    RefHistory<kNarrow> refNarrow;
    std::array<char, 2048U> outNarrow{};
    History<kWide> realWide;
    RefHistory<kWide> refWide;
    std::array<char, 2048U> outWide{};
    while (r.pos < size) {
        drivePair<kNarrow>(realNarrow, refNarrow, outNarrow, r);
        drivePair<kWide>(realWide, refWide, outWide, r);
    }
    return 0;
}
