#ifndef CONSOLECORE_HISTORY_H
#define CONSOLECORE_HISTORY_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "Callback.h"
#include "Config.h"

namespace ConsoleCore {

namespace detail {

// Byte-level bookkeeping for one command-history ring. A plain struct (no span
// members) so it stays ~12 bytes and holds no dangling view into the ring.
struct HistoryState {
    std::uint16_t head{0U};      // byte offset of the oldest entry's leading length
    std::uint16_t tail{0U};      // byte offset where the next entry's leading length is written
    std::uint16_t used{0U};      // total occupied bytes in the ring
    std::uint16_t cursor{0U};    // entry start currently shown, while navigating
    std::uint16_t draftLen{0U};  // length of the saved in-progress line
    std::uint8_t count{0U};      // number of entries held
    // Steps back from the newest entry while paging: 0 = not navigating. A bool would
    // alias `head == tail`, which is exactly what a full ring makes true.
    std::uint8_t navDepth{0U};
};

// Length-framed bidirectional ring. Each entry is [len][payload][len]; `len` is a
// uint8_t when wideFrame is false (maxLineLength <= 254) and a little-endian
// uint16_t when true. Every byte access wraps modulo ring.size().

// Appends `line`, resetting navigation. Rejects blank lines, lines that can never
// fit, a ring that is too small, and a repeat of the newest entry. Evicts the
// oldest entries in O(1) as needed. Returns true when the line was stored.
[[nodiscard]] bool historyPush(HistoryState& state, std::span<std::uint8_t> ring, std::uint8_t maxEntries,
                               bool wideFrame, std::string_view line) noexcept;

// Pages toward older entries. Saves the in-progress line as a draft on the first
// step. Fills outBuf and sets outLen. False when empty or already at the oldest.
[[nodiscard]] bool historyUp(HistoryState& state, std::span<const std::uint8_t> ring, std::span<char> draft,
                             bool wideFrame, std::string_view currentLine, std::span<char> outBuf,
                             std::size_t& outLen) noexcept;

// Pages toward newer entries and finally restores the draft. False when not
// navigating. Fills outBuf and sets outLen.
[[nodiscard]] bool historyDown(HistoryState& state, std::span<const std::uint8_t> ring, std::span<const char> draft,
                               bool wideFrame, std::span<char> outBuf, std::size_t& outLen) noexcept;

void historyDetach(HistoryState& state) noexcept;
void historyClear(HistoryState& state) noexcept;

// Walks oldest-to-newest (1-based index), decoding each entry into scratch and
// calling emit(index, view). Zero heap, handles ring wrap.
void historyForEach(const HistoryState& state, std::span<const std::uint8_t> ring, bool wideFrame,
                    std::span<char> scratch, FunctionRef<void(std::size_t, std::string_view)> emit) noexcept;

}  // namespace detail

// Bidirectional command history. When Cfg.enableHistory is false the class is
// empty, so [[no_unique_address]] History<...> occupies 0 bytes in Console.
template <ConsoleConfig Cfg, bool Enabled = Cfg.enableHistory>
class History;

template <ConsoleConfig Cfg>
class History<Cfg, true> {
public:
    static constexpr ConsoleConfig kConfig = validateConfig(Cfg);
    static constexpr bool kWide = (Cfg.maxLineLength > 254U);

    [[nodiscard]] bool push(std::string_view line) noexcept {
        return detail::historyPush(state_, std::span<std::uint8_t>{ring_}, Cfg.historyMaxEntries, kWide, line);
    }
    [[nodiscard]] bool navigateUp(std::string_view currentLine, std::span<char> outBuf, std::size_t& outLen) noexcept {
        return detail::historyUp(state_, std::span<const std::uint8_t>{ring_}, std::span<char>{draft_}, kWide,
                                 currentLine, outBuf, outLen);
    }
    [[nodiscard]] bool navigateDown(std::span<char> outBuf, std::size_t& outLen) noexcept {
        return detail::historyDown(state_, std::span<const std::uint8_t>{ring_}, std::span<const char>{draft_}, kWide,
                                   outBuf, outLen);
    }
    void detach() noexcept { detail::historyDetach(state_); }
    void clear() noexcept { detail::historyClear(state_); }
    void forEach(std::span<char> scratch, FunctionRef<void(std::size_t, std::string_view)> emit) const noexcept {
        detail::historyForEach(state_, std::span<const std::uint8_t>{ring_}, kWide, scratch, emit);
    }

    [[nodiscard]] std::size_t count() const noexcept { return state_.count; }
    [[nodiscard]] std::size_t usedBytes() const noexcept { return state_.used; }
    [[nodiscard]] bool isNavigating() const noexcept { return state_.navDepth > 0U; }

private:
    std::array<std::uint8_t, Cfg.historyBytes> ring_{};
    std::array<char, Cfg.maxLineLength> draft_{};
    detail::HistoryState state_{};
};

template <ConsoleConfig Cfg>
class History<Cfg, false> {
public:
    static constexpr ConsoleConfig kConfig = validateConfig(Cfg);

    [[nodiscard]] static bool push(std::string_view /*line*/) noexcept { return false; }
    [[nodiscard]] static bool navigateUp(std::string_view /*currentLine*/, std::span<char> /*outBuf*/,
                                         std::size_t& /*outLen*/) noexcept {
        return false;
    }
    [[nodiscard]] static bool navigateDown(std::span<char> /*outBuf*/, std::size_t& /*outLen*/) noexcept {
        return false;
    }
    static void detach() noexcept {}
    static void clear() noexcept {}
    static void forEach(std::span<char> /*scratch*/,
                        FunctionRef<void(std::size_t, std::string_view)> /*emit*/) noexcept {}

    [[nodiscard]] static constexpr std::size_t count() noexcept { return 0U; }
    [[nodiscard]] static constexpr std::size_t usedBytes() noexcept { return 0U; }
    [[nodiscard]] static constexpr bool isNavigating() noexcept { return false; }
};

}  // namespace ConsoleCore

#endif  // CONSOLECORE_HISTORY_H
