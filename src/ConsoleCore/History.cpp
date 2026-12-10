#include "History.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace ConsoleCore::detail {

namespace {

[[nodiscard]] constexpr std::size_t frameSizeOf(bool wideFrame) noexcept { return wideFrame ? 2U : 1U; }

// The history ring stores what the line editor accepts: 0x20..0x7E plus the tab a
// caller may put between words. A blank line is exactly a run of those separators.
[[nodiscard]] constexpr bool isPrintedCommandChar(char c) noexcept { return (c != ' ') && (c != '\t'); }

// pos and frame are both byte offsets into the ring, but swapping them silently
// reads a length from nowhere.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
[[nodiscard]] std::uint16_t readLen(std::span<const std::uint8_t> ring, std::size_t pos, std::size_t frame) noexcept {
    const std::size_t n = ring.size();
    const std::uint16_t lo = ring[pos % n];
    if (frame == 1U) {
        return lo;
    }
    const std::uint16_t hi = ring[(pos + 1U) % n];
    return static_cast<std::uint16_t>(lo | static_cast<std::uint16_t>(hi << 8U));
}

void writeLen(std::span<std::uint8_t> ring, std::size_t pos, std::uint16_t value, std::size_t frame) noexcept {
    const std::size_t n = ring.size();
    ring[pos % n] = static_cast<std::uint8_t>(value & 0xFFU);
    if (frame == 2U) {
        ring[(pos + 1U) % n] = static_cast<std::uint8_t>((static_cast<std::uint32_t>(value) >> 8U) & 0xFFU);
    }
}

void copyIntoRing(std::span<std::uint8_t> ring, std::size_t pos, std::string_view data) noexcept {
    const std::size_t n = ring.size();
    for (std::size_t i = 0U; i < data.size(); ++i) {
        ring[(pos + i) % n] = static_cast<std::uint8_t>(data[i]);
    }
}

// Copies the payload of a length field `len` starting at pos into outBuf, clamped
// to outBuf.size(). Returns the number of bytes copied.
[[nodiscard]] std::size_t readPayload(std::span<const std::uint8_t> ring, std::size_t pos, std::uint16_t len,
                                      std::span<char> outBuf) noexcept {
    const std::size_t n = ring.size();
    const auto want = static_cast<std::size_t>(len);
    const std::size_t take = (want < outBuf.size()) ? want : outBuf.size();
    for (std::size_t i = 0U; i < take; ++i) {
        outBuf[i] = static_cast<char>(ring[(pos + i) % n]);
    }
    return take;
}

[[nodiscard]] bool isBlank(std::string_view line) noexcept {
    // Both analyzers want the algorithm form; keep it a single expression so the lambda
    // body has one branch that every call exercises.
    return std::ranges::all_of(line, [](char c) noexcept { return !isPrintedCommandChar(c); });
}

[[nodiscard]] bool sameAsNewest(std::span<const std::uint8_t> ring, std::size_t tail, std::size_t n, std::size_t frame,
                                std::string_view line) noexcept {
    const std::size_t trailPos = (tail + n - frame) % n;
    const std::uint16_t newLen = readLen(ring, trailPos, frame);
    if (static_cast<std::size_t>(newLen) != line.size()) {
        return false;
    }
    const std::size_t payloadStart = (tail + n - static_cast<std::size_t>(newLen) - frame) % n;
    for (std::size_t i = 0U; i < line.size(); ++i) {
        if (ring[(payloadStart + i) % n] != static_cast<std::uint8_t>(line[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool historyPush(HistoryState& state, std::span<std::uint8_t> ring, std::uint8_t maxEntries, bool wideFrame,
                 std::string_view line) noexcept {
    state.navDepth = 0U;
    state.draftLen = 0U;
    if (isBlank(line)) {
        return false;
    }
    const std::size_t n = ring.size();
    const std::size_t frame = frameSizeOf(wideFrame);
    if ((maxEntries == 0U) || (n < ((2U * frame) + 1U))) {
        return false;
    }
    // The length field is a single uint8_t when !wideFrame and a uint16_t when wideFrame. A
    // line longer than that field wraps into it (300 -> 44 on a narrow ring), so reject it here:
    // checking the payload cap first also keeps line.size() + 2U * frame clear of size_t overflow.
    const std::size_t maxPayload = wideFrame ? 65535U : 255U;
    if (line.size() > maxPayload) {
        return false;
    }
    const std::size_t needed = line.size() + (2U * frame);
    if (needed > n) {
        return false;
    }
    if ((state.count > 0U) && sameAsNewest(ring, state.tail, n, frame, line)) {
        return false;
    }
    while ((state.count >= maxEntries) || ((static_cast<std::size_t>(state.used) + needed) > n)) {
        const std::uint16_t oldLen = readLen(ring, state.head, frame);
        const std::size_t oldSize = static_cast<std::size_t>(oldLen) + (2U * frame);
        state.head = static_cast<std::uint16_t>((static_cast<std::size_t>(state.head) + oldSize) % n);
        state.used = static_cast<std::uint16_t>(static_cast<std::size_t>(state.used) - oldSize);
        --state.count;
    }
    const auto payloadLen = static_cast<std::uint16_t>(line.size());
    writeLen(ring, state.tail, payloadLen, frame);
    copyIntoRing(ring, (static_cast<std::size_t>(state.tail) + frame) % n, line);
    writeLen(ring, (static_cast<std::size_t>(state.tail) + frame + line.size()) % n, payloadLen, frame);
    state.tail = static_cast<std::uint16_t>((static_cast<std::size_t>(state.tail) + needed) % n);
    state.used = static_cast<std::uint16_t>(static_cast<std::size_t>(state.used) + needed);
    ++state.count;
    return true;
}

bool historyUp(HistoryState& state, std::span<const std::uint8_t> ring, std::span<char> draft, bool wideFrame,
               std::string_view currentLine, std::span<char> outBuf, std::size_t& outLen) noexcept {
    // navDepth, not `cursor == head`, bounds the walk: an exactly full ring leaves
    // head == tail, and count == 0 makes `0 >= 0` reject the empty ring too.
    if (state.navDepth >= state.count) {
        return false;
    }
    const std::size_t n = ring.size();
    const std::size_t frame = frameSizeOf(wideFrame);
    if (state.navDepth == 0U) {
        const std::size_t copy = (currentLine.size() < draft.size()) ? currentLine.size() : draft.size();
        for (std::size_t i = 0U; i < copy; ++i) {
            draft[i] = currentLine[i];
        }
        state.draftLen = static_cast<std::uint16_t>(copy);
        state.cursor = state.tail;
    }
    const std::size_t trailPos = (static_cast<std::size_t>(state.cursor) + n - frame) % n;
    const std::uint16_t len = readLen(ring, trailPos, frame);
    const std::size_t step = static_cast<std::size_t>(len) + (2U * frame);
    state.cursor = static_cast<std::uint16_t>((static_cast<std::size_t>(state.cursor) + n - step) % n);
    ++state.navDepth;
    outLen = readPayload(ring, (static_cast<std::size_t>(state.cursor) + frame) % n, len, outBuf);
    return true;
}

bool historyDown(HistoryState& state, std::span<const std::uint8_t> ring, std::span<const char> draft, bool wideFrame,
                 std::span<char> outBuf, std::size_t& outLen) noexcept {
    if (state.navDepth == 0U) {
        return false;
    }
    const std::size_t n = ring.size();
    const std::size_t frame = frameSizeOf(wideFrame);
    --state.navDepth;
    if (state.navDepth == 0U) {
        const auto want = static_cast<std::size_t>(state.draftLen);
        outLen = (want < outBuf.size()) ? want : outBuf.size();
        for (std::size_t i = 0U; i < outLen; ++i) {
            outBuf[i] = draft[i];
        }
        return true;
    }
    const std::uint16_t curLen = readLen(ring, state.cursor, frame);
    const std::size_t step = static_cast<std::size_t>(curLen) + (2U * frame);
    state.cursor = static_cast<std::uint16_t>((static_cast<std::size_t>(state.cursor) + step) % n);
    const std::uint16_t len = readLen(ring, state.cursor, frame);
    outLen = readPayload(ring, (static_cast<std::size_t>(state.cursor) + frame) % n, len, outBuf);
    return true;
}

void historyDetach(HistoryState& state) noexcept { state.navDepth = 0U; }

void historyClear(HistoryState& state) noexcept { state = HistoryState{}; }

void historyForEach(const HistoryState& state, std::span<const std::uint8_t> ring, bool wideFrame,
                    std::span<char> scratch, FunctionRef<void(std::size_t, std::string_view)> emit) noexcept {
    const std::size_t n = ring.size();
    const std::size_t frame = frameSizeOf(wideFrame);
    std::size_t pos = state.head;
    for (std::size_t index = 1U; index <= static_cast<std::size_t>(state.count); ++index) {
        const std::uint16_t len = readLen(ring, pos, frame);
        const std::size_t copy = readPayload(ring, (pos + frame) % n, len, scratch);
        emit(index, std::string_view{scratch.data(), copy});
        pos = (pos + static_cast<std::size_t>(len) + (2U * frame)) % n;
    }
}

}  // namespace ConsoleCore::detail
