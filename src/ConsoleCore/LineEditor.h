#ifndef CONSOLECORE_LINEEDITOR_H
#define CONSOLECORE_LINEEDITOR_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "Callback.h"
#include "Config.h"
#include "Output.h"

namespace ConsoleCore {

// Result of feeding one byte to a LineEditor.
enum class LineEvent : std::uint8_t { None, Submit, Cancelled };

// Function shapes for the optional hooks. Named so callers can build HistoryHooks
// / CompleteHooks aggregate-initialised from lambdas or bound member adapters.
using HistoryUpFn = FunctionRef<bool(std::string_view, std::span<char>, std::size_t&)>;
using HistoryDownFn = FunctionRef<bool(std::span<char>, std::size_t&)>;
using HistoryDetachFn = FunctionRef<void()>;
using CompleteEnumerateFn =
    FunctionRef<void(std::span<const std::string_view>, std::string_view, FunctionRef<void(std::string_view)>)>;

// Bound callbacks into a History<Cfg>. Passed as a (possibly null) pointer: null
// when Cfg.enableHistory is false, so an editor with no history stores nothing.
struct HistoryHooks {
    HistoryUpFn navigateUp;
    HistoryDownFn navigateDown;
    HistoryDetachFn detach;
};

// Completion source. `enumerate(completedWords, prefix, emit)` calls emit once per
// candidate whose prefix matches. Matches CommandTable::enumerateCompletions.
struct CompleteHooks {
    CompleteEnumerateFn enumerate;
};

// Everything a feed() call needs that the editor does not store (owned by the
// caller / Console). Kept out of LineEditor so LineEditor<FullConfig> stays small.
struct EditParams {
    IOutput* out{nullptr};
    const HistoryHooks* history{nullptr};
    const CompleteHooks* complete{nullptr};
    std::span<std::string_view> wordScratch;  // Tab: holds completed words (>= maxTokens)
    std::span<char> charScratch;              // Tab: longest-common-prefix + history recall scratch
    std::string_view prompt;
};

namespace detail {

enum class EscState : std::uint8_t { Normal, GotEsc, InCsi, InSs3, DiscardCsi };

// Per-instance interactive editing state. No pointers, no heap: ~16 bytes.
struct EditState {
    std::uint16_t len{0U};
    std::uint16_t cursor{0U};
    EscState esc{EscState::Normal};
    std::array<char, 8U> csiBuf{};
    std::uint8_t csiLen{0U};
    bool lastWasCr{false};
};

// Byte-by-byte feeders. All branching lives here (not in the template wrappers)
// so per-instantiation branch coverage stays reachable.
[[nodiscard]] LineEvent feedMinimalByte(std::span<char> buf, std::size_t& len, bool& lastWasCr,
                                        const EditParams& params, std::uint8_t byte) noexcept;

[[nodiscard]] LineEvent feedFullByte(EditState& st, std::span<char> buf, const EditParams& params,
                                     std::uint8_t byte) noexcept;

}  // namespace detail

// Per-instance VT100/ANSI line editor with optional history paging and 2-pass
// zero-heap Tab completion. When Cfg.enableLineEditing is false it degrades to a
// minimal buffered reader (CR/LF/CRLF, backspace echo, printable append).
template <ConsoleConfig Cfg, bool Enabled = Cfg.enableLineEditing>
class LineEditor;

template <ConsoleConfig Cfg>
class LineEditor<Cfg, false> {
public:
    static constexpr ConsoleConfig kConfig = validateConfig(Cfg);
    using LenType = std::conditional_t<(Cfg.maxLineLength <= 255U), std::uint8_t, std::uint16_t>;

    [[nodiscard]] LineEvent feed(std::uint8_t byte, const EditParams& params) noexcept {
        std::size_t len = len_;
        const LineEvent event = detail::feedMinimalByte(std::span<char>{buf_}, len, lastWasCr_, params, byte);
        len_ = static_cast<LenType>(len);
        return event;
    }
    [[nodiscard]] std::string_view line() const noexcept { return std::string_view{buf_.data(), len_}; }
    [[nodiscard]] std::size_t cursor() const noexcept { return static_cast<std::size_t>(len_); }
    void clear() noexcept { len_ = 0U; }

private:
    std::array<char, Cfg.maxLineLength> buf_{};
    LenType len_{0U};
    bool lastWasCr_{false};
};

template <ConsoleConfig Cfg>
class LineEditor<Cfg, true> {
public:
    static constexpr ConsoleConfig kConfig = validateConfig(Cfg);

    [[nodiscard]] LineEvent feed(std::uint8_t byte, const EditParams& params) noexcept {
        return detail::feedFullByte(state_, std::span<char>{buf_}, params, byte);
    }
    [[nodiscard]] std::string_view line() const noexcept { return std::string_view{buf_.data(), state_.len}; }
    [[nodiscard]] std::size_t cursor() const noexcept { return state_.cursor; }
    void clear() noexcept {
        state_.len = 0U;
        state_.cursor = 0U;
    }

private:
    std::array<char, Cfg.maxLineLength> buf_{};
    detail::EditState state_{};
};

}  // namespace ConsoleCore

#endif  // CONSOLECORE_LINEEDITOR_H
