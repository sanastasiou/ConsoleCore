#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "ConsoleCore/Callback.h"
#include "ConsoleCore/Config.h"
#include "ConsoleCore/History.h"
#include "test_harness.h"

using ConsoleCore::detail::HistoryState;

namespace {

using EmitFn = ConsoleCore::FunctionRef<void(std::size_t, std::string_view)>;

constexpr std::size_t kRing{64U};

// A config whose lines exceed the uint8_t length prefix: History<kWideCfg> must pick the
// wide (uint16_t) frame at runtime, not just in a static_assert.
constexpr ConsoleCore::ConsoleConfig kWideCfg = ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{
    .maxLineLength = 260U, .historyBytes = 640U, .historyMaxEntries = 4U, .enableHistory = true});

[[nodiscard]] std::span<std::uint8_t> mut(std::array<std::uint8_t, kRing>& ring) noexcept {
    return std::span<std::uint8_t>{ring};
}
[[nodiscard]] std::span<const std::uint8_t> cnst(const std::array<std::uint8_t, kRing>& ring) noexcept {
    return std::span<const std::uint8_t>{ring};
}

// Records how many entries forEach emitted and a digest of the last one.
struct ForEachSpy {
    mutable char lastIdx{'0'};
    mutable char lastLen{'a'};
    mutable std::size_t passes{0U};
    void operator()(std::size_t index, std::string_view text) const noexcept {
        lastIdx = static_cast<char>('0' + static_cast<char>(index));
        lastLen = static_cast<char>('a' + text.size());
        ++passes;
    }
};

// Compares every forEach emission, byte for byte, against the expected oldest-to-newest list.
struct ForEachChecker {
    std::span<const std::string_view> expected;
    mutable std::size_t passes{0U};
    mutable bool ok{true};
    void operator()(std::size_t index, std::string_view text) const noexcept {
        if ((index == 0U) || (index > expected.size()) || (text != expected[index - 1U])) {
            ok = false;
        }
        ++passes;
    }
};

// forEach must emit exactly `expected`, in order, and nothing else.
[[nodiscard]] bool forEachMatches(const HistoryState& st, std::span<const std::uint8_t> ring, bool wideFrame,
                                  std::span<char> scratch, std::span<const std::string_view> expected) noexcept {
    const ForEachChecker checker{expected};
    ConsoleCore::detail::historyForEach(st, ring, wideFrame, scratch, EmitFn{checker});
    return checker.ok && (checker.passes == expected.size());
}

// Walks up to the oldest survivor and back down to the draft, so a head that no longer points at
// the oldest entry fails recall as well as forEach. `expected` is oldest-to-newest.
void checkRecall(HistoryState& st, std::span<const std::uint8_t> ring,
                 std::span<const std::string_view> expected) noexcept {
    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::size_t n{0U};
    for (std::size_t depth = 0U; depth < expected.size(); ++depth) {
        const std::string_view want = expected[expected.size() - 1U - depth];
        CHECK(ConsoleCore::detail::historyUp(st, ring, std::span<char>{draft}, false, "drafting", std::span<char>{out},
                                             n));
        CHECK(std::string_view{out.data(), n} == want);
    }
    CHECK(
        !ConsoleCore::detail::historyUp(st, ring, std::span<char>{draft}, false, "drafting", std::span<char>{out}, n));
    for (std::size_t i = 1U; i < expected.size(); ++i) {
        CHECK(ConsoleCore::detail::historyDown(st, ring, std::span<const char>{draft}, false, std::span<char>{out}, n));
        CHECK(std::string_view{out.data(), n} == expected[i]);
    }
    CHECK(ConsoleCore::detail::historyDown(st, ring, std::span<const char>{draft}, false, std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "drafting");
    ConsoleCore::detail::historyDetach(st);
}

}  // namespace

TEST_CASE(history_push_rejects_blank_oversized_and_tiny) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    CHECK(!ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, {}));       // empty
    CHECK(!ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "  \t "));  // whitespace only
    CHECK(!ConsoleCore::detail::historyPush(st, mut(ring), 0U, false, "ok"));     // maxEntries 0
    std::array<std::uint8_t, 1U> tiny{};
    CHECK(!ConsoleCore::detail::historyPush(st, std::span<std::uint8_t>{tiny}, 4U, false, "ab"));  // ring too small
    const std::string_view oversize{"a very long command line that certainly exceeds the narrow ring capacity"};
    CHECK(!ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, oversize));
    CHECK(st.count == 0U);
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "hello"));
    CHECK(st.count == 1U);
}

TEST_CASE(history_push_skips_only_consecutive_duplicate) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "ab"));   // count 1
    CHECK(!ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "ab"));  // dup of newest
    CHECK(st.count == 1U);
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "cd"));  // same length, different
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "ab"));  // not the newest anymore
    CHECK(st.count == 3U);
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "abc"));  // different length
    CHECK(st.count == 4U);
}

TEST_CASE(history_push_evicts_oldest) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 2U, false, "one"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 2U, false, "two"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 2U, false, "three"));  // evicts by count
    CHECK(st.count == 2U);

    // Byte pressure while count stays below maxEntries: ring of 14 holds exactly two 7-byte entries.
    std::array<std::uint8_t, 14U> tight{};
    HistoryState ts{};
    CHECK(ConsoleCore::detail::historyPush(ts, std::span<std::uint8_t>{tight}, 8U, false, "aaaaa"));
    CHECK(ConsoleCore::detail::historyPush(ts, std::span<std::uint8_t>{tight}, 8U, false, "bbbbb"));
    CHECK(ConsoleCore::detail::historyPush(ts, std::span<std::uint8_t>{tight}, 8U, false, "ccccc"));  // evicts by bytes
    CHECK(ts.count == 2U);  // three pushes, one evicted: proves byte eviction
}

TEST_CASE(history_eviction_advances_head_across_varied_lengths) {
    // Review #1026 Mutant A (`head = oldSize % n`) survived because every earlier eviction had
    // head == 0, making `head + oldSize` identical. Here the 2nd evicts from head == 6 and the
    // 3rd wraps head past the ring end, so the accumulation and the modulo both have to be right.
    std::array<std::uint8_t, 20U> ring{};
    HistoryState st{};
    auto m = [&ring]() noexcept { return std::span<std::uint8_t>{ring}; };
    auto c = [&ring]() noexcept { return std::span<const std::uint8_t>{ring}; };
    std::array<char, 16U> scratch{};

    CHECK(ConsoleCore::detail::historyPush(st, m(), 4U, false, "aaaa"));   // 4 + 2 = 6 B
    CHECK(ConsoleCore::detail::historyPush(st, m(), 4U, false, "bbbbb"));  // 5 + 2 = 7 B
    CHECK((st.count == 2U) && (st.head == 0U) && (st.used == 13U));

    // 13 + 8 > 20: evicts "aaaa" from head == 0, advancing head to 6.
    const std::string_view afterFirst[]{std::string_view{"bbbbb"}, std::string_view{"cccccc"}};
    CHECK(ConsoleCore::detail::historyPush(st, m(), 4U, false, "cccccc"));
    CHECK((st.count == 2U) && (st.head == 6U) && (st.used == 15U));
    CHECK(forEachMatches(st, c(), false, std::span<char>{scratch}, std::span<const std::string_view>{afterFirst}));
    checkRecall(st, c(), std::span<const std::string_view>{afterFirst});

    // 15 + 9 > 20: evicts "bbbbb" from head == 6 != 0, advancing head to 13.
    const std::string_view afterSecond[]{std::string_view{"cccccc"}, std::string_view{"ddddddd"}};
    CHECK(ConsoleCore::detail::historyPush(st, m(), 4U, false, "ddddddd"));
    CHECK((st.count == 2U) && (st.head == 13U) && (st.used == 17U));
    CHECK(forEachMatches(st, c(), false, std::span<char>{scratch}, std::span<const std::string_view>{afterSecond}));
    checkRecall(st, c(), std::span<const std::string_view>{afterSecond});

    // 17 + 10 > 20: evicts "cccccc" from head == 13, wrapping head to (13 + 8) % 20 == 1.
    const std::string_view afterThird[]{std::string_view{"ddddddd"}, std::string_view{"eeeeeeee"}};
    CHECK(ConsoleCore::detail::historyPush(st, m(), 4U, false, "eeeeeeee"));
    CHECK((st.count == 2U) && (st.head == 1U) && (st.used == 19U));
    CHECK(forEachMatches(st, c(), false, std::span<char>{scratch}, std::span<const std::string_view>{afterThird}));
    checkRecall(st, c(), std::span<const std::string_view>{afterThird});
}

TEST_CASE(history_navigation_saves_and_restores_draft) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "first"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "second"));

    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::size_t n{0U};

    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "typing", std::span<char>{out},
                                         n));
    CHECK(std::string_view{out.data(), n} == "second");
    CHECK(st.navDepth > 0U);
    CHECK(st.draftLen == 6U);

    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "x", std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "first");
    CHECK(!ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "x", std::span<char>{out}, n));

    CHECK(
        ConsoleCore::detail::historyDown(st, cnst(ring), std::span<const char>{draft}, false, std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "second");
    CHECK(
        ConsoleCore::detail::historyDown(st, cnst(ring), std::span<const char>{draft}, false, std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "typing");
    CHECK(st.navDepth == 0U);
}

TEST_CASE(history_navigation_clamps_and_edges) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState empty{};
    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::size_t n{0U};
    CHECK(!ConsoleCore::detail::historyUp(empty, cnst(ring), std::span<char>{draft}, false, "x", std::span<char>{out},
                                          n));
    CHECK(!ConsoleCore::detail::historyDown(empty, cnst(ring), std::span<const char>{draft}, false,
                                            std::span<char>{out}, n));

    // Draft longer than the draft buffer is clamped to draft.size().
    HistoryState st{};
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "only"));
    std::array<char, 2U> tinyDraft{};
    std::size_t n2{0U};
    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{tinyDraft}, false, "abcdefgh",
                                         std::span<char>{out}, n2));
    CHECK(st.draftLen == 2U);

    // Recall output longer than outBuf is clamped to outBuf.size().
    std::array<char, 2U> tinyOut{};
    HistoryState st4{};
    CHECK(ConsoleCore::detail::historyPush(st4, mut(ring), 4U, false, "longer-entry"));
    std::size_t n3{0U};
    CHECK(ConsoleCore::detail::historyUp(st4, cnst(ring), std::span<char>{draft}, false, "", std::span<char>{tinyOut},
                                         n3));
    CHECK(n3 == 2U);
}

TEST_CASE(history_draft_restore_clamped) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "a"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "bb"));
    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::array<char, 2U> tinyOut{};
    std::size_t n{0U};
    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "longdraft",
                                         std::span<char>{out}, n));  // draft "longdraft" (9) saved
    CHECK(st.draftLen == 9U);
    CHECK(ConsoleCore::detail::historyDown(st, cnst(ring), std::span<const char>{draft}, false,
                                           std::span<char>{tinyOut}, n));  // restore clamped to tinyOut
    CHECK(n == 2U);
}

TEST_CASE(history_wraparound_detach_clear) {
    std::array<std::uint8_t, 20U> ring{};
    HistoryState st{};
    auto m = [&ring]() noexcept { return std::span<std::uint8_t>{ring}; };
    auto c = [&ring]() noexcept { return std::span<const std::uint8_t>{ring}; };
    CHECK(ConsoleCore::detail::historyPush(st, m(), 2U, false, "aaaa"));
    CHECK(ConsoleCore::detail::historyPush(st, m(), 2U, false, "bbbb"));
    CHECK(ConsoleCore::detail::historyPush(st, m(), 2U, false, "cccc"));  // evict aaaa, head advances
    CHECK(st.head > 0U);
    CHECK(ConsoleCore::detail::historyPush(st, m(), 2U, false, "dddd"));  // write wraps past ring end

    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::size_t n{0U};
    CHECK(ConsoleCore::detail::historyUp(st, c(), std::span<char>{draft}, false, "", std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "dddd");  // read across the wrap boundary
    ConsoleCore::detail::historyDetach(st);
    CHECK(st.navDepth == 0U);
    ConsoleCore::detail::historyClear(st);
    CHECK(st.count == 0U);
    CHECK(st.head == 0U);
    CHECK(st.tail == 0U);
}

TEST_CASE(history_up_down_exactly_full_single_entry) {
    // 14-byte ring + a 12-char entry: 12 + 2 frame bytes fills it exactly, so head ==
    // tail and the old `cursor == head` stop-test aborted recall before it returned.
    std::array<std::uint8_t, 14U> ring{};
    HistoryState st{};
    const std::string_view entry{"abcdefghijkl"};
    CHECK(ConsoleCore::detail::historyPush(st, std::span<std::uint8_t>{ring}, 8U, false, entry));
    CHECK(st.used == ring.size());
    CHECK(st.head == st.tail);
    CHECK(st.count == 1U);

    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::size_t n{0U};
    CHECK(ConsoleCore::detail::historyUp(st, std::span<const std::uint8_t>{ring}, std::span<char>{draft}, false, "wip",
                                         std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == entry);
    CHECK(st.navDepth == 1U);
    CHECK(!ConsoleCore::detail::historyUp(st, std::span<const std::uint8_t>{ring}, std::span<char>{draft}, false, "wip",
                                          std::span<char>{out}, n));  // navDepth == count: already oldest
    CHECK(ConsoleCore::detail::historyDown(st, std::span<const std::uint8_t>{ring}, std::span<const char>{draft}, false,
                                           std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "wip");  // the draft still returns with head == tail
    CHECK(st.navDepth == 0U);
    CHECK(!ConsoleCore::detail::historyDown(st, std::span<const std::uint8_t>{ring}, std::span<const char>{draft},
                                            false, std::span<char>{out}, n));
}

TEST_CASE(history_up_down_exactly_full_three_entries) {
    // Stock FullConfig ring (384 bytes) with three 126-char entries: 3 * 128 == 384.
    ConsoleCore::History<ConsoleCore::FullConfig> hist{};
    std::array<std::array<char, 126U>, 3U> lines{};
    lines[0].fill('p');
    lines[1].fill('q');
    lines[2].fill('r');
    for (const auto& line : lines) {
        CHECK(hist.push(std::string_view{line.data(), line.size()}));
    }
    CHECK(hist.usedBytes() == 384U);
    CHECK(hist.count() == 3U);

    std::array<char, 128U> out{};
    std::size_t n{0U};
    CHECK(hist.navigateUp("wip", out, n));
    CHECK((n == 126U) && (out[0] == 'r') && hist.isNavigating());
    CHECK(hist.navigateUp("wip", out, n));
    CHECK((n == 126U) && (out[0] == 'q'));
    CHECK(hist.navigateUp("wip", out, n));
    CHECK((n == 126U) && (out[0] == 'p'));  // the oldest, which sits at head == tail
    CHECK(!hist.navigateUp("wip", out, n));

    CHECK(hist.navigateDown(out, n));
    CHECK((n == 126U) && (out[0] == 'q') && hist.isNavigating());
    CHECK(hist.navigateDown(out, n));
    CHECK((n == 126U) && (out[0] == 'r'));
    CHECK(hist.navigateDown(out, n));
    CHECK(std::string_view{out.data(), n} == "wip");
    CHECK(!hist.isNavigating());
    CHECK(!hist.navigateDown(out, n));
}

TEST_CASE(history_narrow_ring_rejects_line_over_uint8_length) {
    // Review #1033 + #1035: History<FullConfig> is a 384-byte narrow ring (wideFrame == false)
    // that frames every entry's length in a single uint8_t. A line longer than 255 must be
    // rejected, because historyPush otherwise stores line.size() truncated to that byte (300
    // becomes 44) and silently corrupts the entry on recall and eviction.
    ConsoleCore::History<ConsoleCore::FullConfig> hist{};
    std::array<char, 300U> buf{};
    buf.fill('a');
    const std::string_view line255{buf.data(), 255U};
    const std::string_view line256{buf.data(), 256U};
    const std::string_view line300{buf.data(), 300U};

    CHECK(hist.push(line255));  // 255 == the uint8_t cap: accepted.
    CHECK(hist.count() == 1U);
    CHECK(hist.usedBytes() == 257U);  // 255 + 2 * frame(1).

    std::array<char, 300U> out{};
    std::size_t n{0U};
    CHECK(hist.navigateUp("seed", out, n));  // exact recall of the 255-byte entry.
    CHECK((n == 255U) && (std::string_view{out.data(), n} == line255));
    hist.detach();

    CHECK(!hist.push(line256));  // 256 > 255: rejected, ring left untouched.
    CHECK(hist.count() == 1U);
    CHECK(hist.usedBytes() == 257U);
    CHECK(!hist.push(line300));  // 300 > 255: rejected, not wrapped into a 44-byte length.
    CHECK(hist.count() == 1U);
    CHECK(hist.usedBytes() == 257U);

    CHECK(hist.navigateUp("seed", out, n));  // the sole survivor is still byte-exact.
    CHECK((n == 255U) && (std::string_view{out.data(), n} == line255));
    hist.detach();

    // A short push now fits alongside (257 + 4 <= 384) instead of evicting the corrupt entry,
    // proving the rejected pushes never damaged the ring.
    CHECK(hist.push("ok"));
    CHECK(hist.count() == 2U);
    CHECK(hist.usedBytes() == 261U);

    const std::string_view survivors[]{line255, std::string_view{"ok"}};
    std::array<char, 300U> scratch{};
    const ForEachChecker checker{std::span<const std::string_view>{survivors}};
    hist.forEach(scratch, EmitFn{checker});
    CHECK(checker.ok && (checker.passes == 2U));
}

TEST_CASE(history_foreach_walks_and_clamps) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    std::array<char, 32U> scratch{};
    ForEachSpy spy{};
    ConsoleCore::detail::historyForEach(st, cnst(ring), false, std::span<char>{scratch}, EmitFn{spy});
    CHECK(spy.passes == 0U);

    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "alpha"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "beta"));
    ConsoleCore::detail::historyForEach(st, cnst(ring), false, std::span<char>{scratch}, EmitFn{spy});
    CHECK(spy.passes == 2U);
    CHECK(spy.lastIdx == '2');

    std::array<char, 2U> tinyScratch{};
    ConsoleCore::detail::historyForEach(st, cnst(ring), false, std::span<char>{tinyScratch}, EmitFn{spy});
    CHECK(spy.lastLen == static_cast<char>('a' + 2U));  // truncated to scratch size
}

TEST_CASE(history_wide_frame_roundtrip) {
    std::array<std::uint8_t, 300U> ring{};
    HistoryState st{};
    std::array<char, 258U> wideBytes{};
    for (char& ch : wideBytes) {
        ch = 'z';
    }
    const std::string_view line{wideBytes.data(), wideBytes.size()};  // 258 > 254: needs the 4-byte frame
    CHECK(ConsoleCore::detail::historyPush(st, std::span<std::uint8_t>{ring}, 4U, true, line));
    CHECK(st.used == static_cast<std::uint16_t>(line.size() + 4U));
    CHECK(!ConsoleCore::detail::historyPush(st, std::span<std::uint8_t>{ring}, 4U, true, line));  // dup via wide read

    std::array<char, 256U> draft{};
    std::array<char, 260U> out{};
    std::size_t n{0U};
    CHECK(ConsoleCore::detail::historyUp(st, std::span<const std::uint8_t>{ring}, std::span<char>{draft}, true, "q",
                                         std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == line);
}

TEST_CASE(history_wrapper_enabled) {
    ConsoleCore::History<ConsoleCore::FullConfig> hist{};
    CHECK(hist.count() == 0U);
    CHECK(hist.push("ping"));
    CHECK(hist.push("pong"));
    CHECK(!hist.push("pong"));  // dup
    CHECK(hist.count() == 2U);
    CHECK(hist.usedBytes() > 0U);

    std::array<char, 32U> out{};
    std::size_t n{0U};
    CHECK(hist.navigateUp("drafted", out, n));
    CHECK(std::string_view{out.data(), n} == "pong");
    CHECK(hist.isNavigating());
    CHECK(hist.navigateDown(out, n));
    CHECK(!hist.isNavigating());

    std::array<char, 32U> scratch{};
    ForEachSpy spy{};
    hist.forEach(scratch, EmitFn{spy});
    CHECK(spy.passes == 2U);

    hist.detach();
    hist.clear();
    CHECK(hist.count() == 0U);
}

TEST_CASE(history_push_during_navigation_resets_state) {
    std::array<std::uint8_t, kRing> ring{};
    HistoryState st{};
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "one"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "two"));
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "three"));

    std::array<char, 16U> draft{};
    std::array<char, 16U> out{};
    std::size_t n{0U};
    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "typing", std::span<char>{out},
                                         n));
    CHECK(std::string_view{out.data(), n} == "three");
    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "x", std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "two");
    CHECK(st.navDepth > 0U);

    // A push while navigating (no detach first) must leave the newest entry recallable.
    CHECK(ConsoleCore::detail::historyPush(st, mut(ring), 4U, false, "four"));
    CHECK(st.navDepth == 0U);
    CHECK(ConsoleCore::detail::historyUp(st, cnst(ring), std::span<char>{draft}, false, "x", std::span<char>{out}, n));
    CHECK(std::string_view{out.data(), n} == "four");
}

TEST_CASE(history_wide_config_wrapper_roundtrip) {
    static_assert(ConsoleCore::History<kWideCfg>::kWide);
    ConsoleCore::History<kWideCfg> hist{};
    std::array<char, 260U> wide{};
    wide.fill('w');
    const std::string_view longLine{wide.data(), 256U};  // > 254: needs the 4-byte wide frame
    CHECK(hist.push(longLine));
    CHECK(hist.push("short"));
    CHECK(hist.count() == 2U);
    CHECK(hist.usedBytes() == (256U + 4U) + (5U + 4U));

    std::array<char, 260U> out{};
    std::size_t n{0U};
    CHECK(hist.navigateUp("q", out, n));
    CHECK(std::string_view{out.data(), n} == "short");
    CHECK(hist.isNavigating());
    CHECK(hist.navigateUp("q", out, n));
    CHECK(std::string_view{out.data(), n} == longLine);
    CHECK(hist.navigateDown(out, n));
    CHECK(std::string_view{out.data(), n} == "short");
    CHECK(hist.navigateDown(out, n));
    CHECK(std::string_view{out.data(), n} == "q");  // the draft returns
    CHECK(!hist.isNavigating());

    std::array<char, 260U> scratch{};
    ForEachSpy spy{};
    hist.forEach(scratch, EmitFn{spy});
    CHECK(spy.passes == 2U);

    hist.detach();
    hist.clear();
    CHECK((hist.count() == 0U) && (hist.usedBytes() == 0U));
}

TEST_CASE(history_wide_eviction_sizes_the_wide_frame) {
    // Review #1026 Mutant B (eviction using `2U` instead of `2U * frame`) survived because no
    // entry was ever evicted while wideFrame == true. kWideCfg frames each entry with 4 bytes.
    ConsoleCore::History<kWideCfg> hist{};
    std::array<char, 256U> wideA{};
    std::array<char, 256U> wideB{};
    std::array<char, 256U> wideC{};
    std::array<char, 258U> wideD{};
    wideA.fill('A');
    wideB.fill('B');
    wideC.fill('C');
    wideD.fill('D');
    const std::string_view lineA{wideA.data(), wideA.size()};  // 256 + 4 = 260 B
    const std::string_view lineB{wideB.data(), wideB.size()};
    const std::string_view lineC{wideC.data(), wideC.size()};
    const std::string_view lineD{wideD.data(), wideD.size()};  // 258 + 4 = 262 B

    CHECK(hist.push(lineA));
    CHECK(hist.push(lineB));
    CHECK((hist.count() == 2U) && (hist.usedBytes() == 520U));

    // 520 + 260 > 640: evicts lineA from head == 0, head advances by a full 260 B frame.
    CHECK(hist.push(lineC));
    CHECK((hist.count() == 2U) && (hist.usedBytes() == 520U));

    // 520 + 262 > 640: evicts lineB from head == 260 != 0, wrapping head to 520.
    CHECK(hist.push(lineD));
    CHECK((hist.count() == 2U) && (hist.usedBytes() == 522U));

    const std::string_view survivors[]{lineC, lineD};
    std::array<char, 260U> scratch{};
    const ForEachChecker checker{std::span<const std::string_view>{survivors}};
    hist.forEach(scratch, EmitFn{checker});
    CHECK(checker.ok && (checker.passes == 2U));

    std::array<char, 260U> out{};
    std::size_t n{0U};
    CHECK(hist.navigateUp("drafted", out, n));
    CHECK(std::string_view{out.data(), n} == lineD);
    CHECK(hist.navigateUp("drafted", out, n));
    CHECK(std::string_view{out.data(), n} == lineC);
    CHECK(!hist.navigateUp("drafted", out, n));
    CHECK(hist.navigateDown(out, n));
    CHECK(std::string_view{out.data(), n} == lineD);
    CHECK(hist.navigateDown(out, n));
    CHECK(std::string_view{out.data(), n} == "drafted");
    CHECK(!hist.isNavigating());
}

TEST_CASE(history_wrapper_disabled) {
    ConsoleCore::History<ConsoleCore::MinimalConfig> hist{};
    std::array<char, 8U> out{};
    std::array<char, 8U> scratch{};
    std::size_t n{0U};
    ForEachSpy spy{};
    CHECK(!hist.push("x"));
    CHECK(!hist.navigateUp("x", out, n));
    CHECK(!hist.navigateDown(out, n));
    hist.detach();
    hist.clear();
    hist.forEach(scratch, EmitFn{spy});
    CHECK(spy.passes == 0U);
    CHECK(hist.count() == 0U);
    CHECK(hist.usedBytes() == 0U);
    CHECK(!hist.isNavigating());

    static_assert(std::is_empty_v<ConsoleCore::History<ConsoleCore::MinimalConfig>>);
    static_assert(ConsoleCore::History<ConsoleCore::FullConfig>::kConfig.historyBytes == 384U);
    static_assert(!ConsoleCore::History<ConsoleCore::FullConfig>::kWide);
    static_assert(sizeof(ConsoleCore::History<ConsoleCore::MinimalConfig>) == 1U);
}
