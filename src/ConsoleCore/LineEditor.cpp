#include "LineEditor.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace ConsoleCore::detail {

namespace {

constexpr std::size_t kCsiBufSize{8U};
constexpr std::uint16_t kCsiSpace{80U};

[[nodiscard]] bool isFinal(std::uint8_t b) noexcept { return (b >= 0x40U) && (b <= 0x7EU); }
[[nodiscard]] bool isParam(std::uint8_t b) noexcept { return (b >= 0x20U) && (b <= 0x3FU); }

void writeUint(IOutput* out, std::uint16_t v) noexcept {
    // Only ever called with v >= 1 (redrawLine guards back > 0), so no zero special case.
    std::array<char, 5U> digits{};
    std::size_t pos{digits.size()};
    while (v > 0U) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
        digits[pos - 1U] = static_cast<char>('0' + static_cast<char>(v % 10U));
        pos -= 1U;
        v = static_cast<std::uint16_t>(v / 10U);
    }
    const std::span<char> buffer{digits};
    const std::span<char> tail = buffer.subspan(pos);
    out->write(std::string_view{tail.data(), tail.size()});
}

void redrawLine(const EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    p.out->write("\r");
    p.out->write(p.prompt);
    p.out->write(std::string_view{buf.data(), st.len});
    p.out->write("\x1b[K");
    const auto back = static_cast<std::uint16_t>(st.len - st.cursor);
    if (back > 0U) {
        p.out->write("\x1b[");
        writeUint(p.out, back);
        p.out->write("D");
    }
}

void home(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    st.cursor = 0U;
    redrawLine(st, buf, p);
}

void goEnd(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    st.cursor = st.len;
    redrawLine(st, buf, p);
}

void moveLeft(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (st.cursor > 0U) {
        --st.cursor;
    }
    redrawLine(st, buf, p);
}

void moveRight(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (st.cursor < st.len) {
        ++st.cursor;
    }
    redrawLine(st, buf, p);
}

void insertChar(EditState& st, std::span<char> buf, const EditParams& p, char c) noexcept {
    if (st.len >= buf.size()) {
        return;
    }
    for (std::size_t i = st.len; i > st.cursor; --i) {
        buf[i] = buf[i - 1U];
    }
    buf[st.cursor] = c;
    ++st.len;
    ++st.cursor;
    redrawLine(st, buf, p);
}

void backspaceAt(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (st.cursor == 0U) {
        return;
    }
    for (std::size_t i = st.cursor - 1U; i + 1U < st.len; ++i) {
        buf[i] = buf[i + 1U];
    }
    --st.len;
    --st.cursor;
    redrawLine(st, buf, p);
}

void deleteAt(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (st.cursor >= st.len) {
        return;
    }
    for (std::size_t i = st.cursor; i + 1U < st.len; ++i) {
        buf[i] = buf[i + 1U];
    }
    --st.len;
    redrawLine(st, buf, p);
}

void killLine(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    st.len = st.cursor;
    redrawLine(st, buf, p);
}

void killToStart(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    const std::size_t removed = st.cursor;
    const std::size_t keep = static_cast<std::size_t>(st.len) - removed;
    for (std::size_t i = 0U; i < keep; ++i) {
        buf[i] = buf[removed + i];
    }
    st.len = static_cast<std::uint16_t>(keep);
    st.cursor = 0U;
    redrawLine(st, buf, p);
}

void killWord(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    std::size_t i = st.cursor;
    while ((i > 0U) && (buf[i - 1U] == ' ')) {
        --i;
    }
    while ((i > 0U) && (buf[i - 1U] != ' ')) {
        --i;
    }
    const std::size_t removed = static_cast<std::size_t>(st.cursor) - i;
    const std::size_t tail = static_cast<std::size_t>(st.len) - static_cast<std::size_t>(st.cursor);
    for (std::size_t k = 0U; k < tail; ++k) {
        buf[i + k] = buf[static_cast<std::size_t>(st.cursor) + k];
    }
    st.len = static_cast<std::uint16_t>(static_cast<std::size_t>(st.len) - removed);
    st.cursor = static_cast<std::uint16_t>(i);
    redrawLine(st, buf, p);
}

void recallUp(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (p.history == nullptr) {
        return;
    }
    std::size_t n{0U};
    if (p.history->navigateUp(std::string_view{buf.data(), st.len}, p.charScratch, n)) {
        st.len = (n < buf.size()) ? static_cast<std::uint16_t>(n) : static_cast<std::uint16_t>(buf.size());
        for (std::size_t i = 0U; i < st.len; ++i) {
            buf[i] = p.charScratch[i];
        }
        st.cursor = st.len;
        redrawLine(st, buf, p);
    }
}

void recallDown(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (p.history == nullptr) {
        return;
    }
    std::size_t n{0U};
    if (p.history->navigateDown(p.charScratch, n)) {
        st.len = (n < buf.size()) ? static_cast<std::uint16_t>(n) : static_cast<std::uint16_t>(buf.size());
        for (std::size_t i = 0U; i < st.len; ++i) {
            buf[i] = p.charScratch[i];
        }
        st.cursor = st.len;
        redrawLine(st, buf, p);
    }
}

// Abandon history paging after an edit of a recalled line, so the next Up starts
// from the newest entry again. A null history (Cfg.enableHistory false) is a no-op.
void detachHistory(const EditParams& p) noexcept {
    if (p.history != nullptr) {
        p.history->detach();
    }
}

// Shared cursor/function-key dispatch: the CSI finals (ESC [ A..D H F) and the
// SS3 finals (ESC O A..D H F) resolve to the same navigation. Unknown keys ignored.
void applyNavKey(EditState& st, std::span<char> buf, const EditParams& p, char key) noexcept {
    switch (key) {
        case 'A':
            recallUp(st, buf, p);
            break;
        case 'B':
            recallDown(st, buf, p);
            break;
        case 'C':
            moveRight(st, buf, p);
            break;
        case 'D':
            moveLeft(st, buf, p);
            break;
        case 'H':
            home(st, buf, p);
            break;
        case 'F':
            goEnd(st, buf, p);
            break;
        default:
            break;
    }
}

// Apply a finished CSI parameter sequence with the given final byte.
void applySequence(EditState& st, std::span<char> buf, const EditParams& p, char finalByte) noexcept {
    if (finalByte != '~') {
        applyNavKey(st, buf, p, finalByte);
        return;
    }
    // Only a single-digit parameter is a Home/End/Delete code. Multi-digit function
    // keys (F5 "ESC[15~", F6 "ESC[17~", "ESC[31~") and an empty parameter are rejected.
    if (st.csiLen == 1U) {
        const char code = st.csiBuf.front();
        if ((code == '1') || (code == '7')) {
            home(st, buf, p);
        } else if ((code == '4') || (code == '8')) {
            goEnd(st, buf, p);
        } else if (code == '3') {
            deleteAt(st, buf, p);
            detachHistory(p);
        }
    }
}

// Advance the VT100 state machine one byte. Called only while st.esc != Normal
// (the caller routes ESC and normal input first), so an if-chain keyed on the
// live states needs no unreachable Normal arm.
void handleEscape(EditState& st, std::span<char> buf, const EditParams& p, std::uint8_t byte) noexcept {
    if (st.esc == EscState::GotEsc) {
        if (byte == static_cast<std::uint8_t>('[')) {
            st.esc = EscState::InCsi;
            st.csiLen = 0U;
        } else if (byte == static_cast<std::uint8_t>('O')) {
            st.esc = EscState::InSs3;
        } else {
            st.esc = EscState::Normal;
        }
    } else if (st.esc == EscState::InSs3) {
        // DECCKM application cursor keys: ESC O A/B/C/D/H/F. Anything else (e.g.
        // ESC O ~ or an unknown SS3 byte) resets without editing.
        applyNavKey(st, buf, p, static_cast<char>(byte));
        st.esc = EscState::Normal;
    } else if (st.esc == EscState::InCsi) {
        if (isParam(byte)) {
            if (st.csiLen < kCsiBufSize) {
                // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index)
                st.csiBuf[st.csiLen] = static_cast<char>(byte);
                ++st.csiLen;
            } else {
                st.esc = EscState::DiscardCsi;
            }
        } else if (isFinal(byte)) {
            applySequence(st, buf, p, static_cast<char>(byte));
            st.esc = EscState::Normal;
        } else {
            st.esc = EscState::Normal;
        }
    } else {  // DiscardCsi: swallow parameter bytes, end on anything else.
        if (!isParam(byte)) {
            st.esc = EscState::Normal;
        }
    }
}

// Splice buf[start..end) -> replacement[0..replLen), clamped to capacity, moving
// the tail out of the way. Returns the new cursor (= start + replLen, clamped).
std::size_t spliceTail(EditState& st, std::span<char> buf, std::size_t start, std::size_t end, std::span<char> repl,
                       bool trailingSpace) noexcept {
    const std::size_t cap = buf.size();
    const std::size_t replLen = std::min(repl.size(), cap - start);  // start <= cap always holds
    const bool space = trailingSpace && ((start + replLen) < cap);
    const std::size_t dest = start + replLen + (space ? 1U : 0U);
    std::size_t tail = static_cast<std::size_t>(st.len) - end;
    if ((dest + tail) > cap) {
        tail = cap - dest;
    }
    // dest >= end always holds here (the LCP is never shorter than the region it
    // replaces), so the backward copy is the only move direction that is needed.
    for (std::size_t i = tail; i > 0U; --i) {
        buf[dest + i - 1U] = buf[end + i - 1U];
    }
    for (std::size_t i = 0U; i < replLen; ++i) {
        buf[start + i] = repl[i];
    }
    if (space) {
        buf[start + replLen] = ' ';
    }
    st.len = static_cast<std::uint16_t>(dest + tail);
    return (dest < cap) ? dest : cap;
}

struct LcpState {
    std::span<char> lcp;
    mutable std::size_t lcpLen{0U};
    mutable std::size_t maxLen{0U};
    mutable std::size_t count{0U};

    void operator()(std::string_view cand) const noexcept {
        if (count == 0U) {
            lcpLen = (cand.size() < lcp.size()) ? cand.size() : lcp.size();
            for (std::size_t i = 0U; i < lcpLen; ++i) {
                lcp[i] = cand[i];
            }
            maxLen = cand.size();
        } else {
            std::size_t j = 0U;
            while ((j < lcpLen) && (j < cand.size()) && (lcp[j] == cand[j])) {
                ++j;
            }
            lcpLen = j;
            maxLen = std::max(cand.size(), maxLen);
        }
        ++count;
    }
};

struct ListState {
    IOutput* out{nullptr};
    std::size_t colWidth{0U};
    std::size_t cols{0U};
    mutable std::size_t col{0U};

    void operator()(std::string_view cand) const noexcept {
        out->write(cand);
        for (std::size_t pad = cand.size(); pad < colWidth; ++pad) {
            out->putChar(' ');
        }
        ++col;
        if (col >= cols) {
            out->write("\r\n");
            col = 0U;
        }
    }
};

// Completing at the cursor. Returns true only when the buffer was actually edited
// (a unique match or a common-prefix extension), so the caller can detach history.
[[nodiscard]] bool runCompletion(EditState& st, std::span<char> buf, const EditParams& p) noexcept {
    if (p.complete == nullptr) {
        return false;
    }
    const std::string_view line{buf.data(), st.cursor};
    std::size_t prefixStart = line.size();
    while ((prefixStart > 0U) && (line[prefixStart - 1U] != ' ')) {
        --prefixStart;
    }
    const std::string_view prefix = line.substr(prefixStart);
    const std::string_view head = line.substr(0U, prefixStart);

    std::size_t wc = 0U;
    std::size_t i = 0U;
    while ((i < head.size()) && (wc < p.wordScratch.size())) {
        while ((i < head.size()) && (head[i] == ' ')) {
            ++i;
        }
        const std::size_t wordStart = i;
        while ((i < head.size()) && (head[i] != ' ')) {
            ++i;
        }
        if (i > wordStart) {
            p.wordScratch[wc] = head.substr(wordStart, i - wordStart);
            ++wc;
        }
    }
    const std::span<const std::string_view> words{p.wordScratch.data(), wc};

    const std::span<char> charScratch = p.charScratch.first(buf.size());
    const LcpState pass1{.lcp = charScratch, .lcpLen = 0U, .maxLen = 0U, .count = 0U};
    p.complete->enumerate(words, prefix, FunctionRef<void(std::string_view)>{pass1});
    if (pass1.count == 0U) {
        return false;
    }

    const bool atEnd = (static_cast<std::size_t>(st.cursor) == static_cast<std::size_t>(st.len));
    const std::span<char> replacement = charScratch.first(pass1.lcpLen);
    if (pass1.count == 1U) {
        st.cursor = static_cast<std::uint16_t>(
            spliceTail(st, buf, prefixStart, static_cast<std::size_t>(st.cursor), replacement, atEnd));
        redrawLine(st, buf, p);
        return true;
    }
    if (pass1.lcpLen > prefix.size()) {
        st.cursor = static_cast<std::uint16_t>(
            spliceTail(st, buf, prefixStart, static_cast<std::size_t>(st.cursor), replacement, false));
        redrawLine(st, buf, p);
        return true;
    }

    // Ambiguous: list every candidate in aligned columns.
    const std::size_t colWidth = pass1.maxLen + 2U;
    std::size_t cols = static_cast<std::size_t>(kCsiSpace) / colWidth;
    cols = std::max<std::size_t>(cols, 1U);
    p.out->write("\r\n");
    const ListState lister{.out = p.out, .colWidth = colWidth, .cols = cols, .col = 0U};
    p.complete->enumerate(words, prefix, FunctionRef<void(std::string_view)>{lister});
    if (lister.col != 0U) {
        p.out->write("\r\n");
    }
    redrawLine(st, buf, p);
    return false;
}

}  // namespace

LineEvent feedMinimalByte(std::span<char> buf, std::size_t& len, bool& lastWasCr, const EditParams& params,
                          std::uint8_t byte) noexcept {
    const bool wasCr = lastWasCr;
    lastWasCr = (byte == '\r');
    switch (byte) {
        case '\r':
            params.out->write("\r\n");
            return LineEvent::Submit;
        case '\n':
            if (wasCr) {
                return LineEvent::None;
            }
            params.out->write("\r\n");
            return LineEvent::Submit;
        case 0x08U:
        case 0x7FU:
            if (len > 0U) {
                --len;
                params.out->write("\b \b");
            }
            return LineEvent::None;
        default:
            if ((byte >= 0x20U) && (byte <= 0x7EU)) {
                if (len < buf.size()) {
                    buf[len] = static_cast<char>(byte);
                    ++len;
                    params.out->putChar(static_cast<char>(byte));
                }
            }
            return LineEvent::None;
    }
}

LineEvent feedFullByte(EditState& st, std::span<char> buf, const EditParams& params, std::uint8_t byte) noexcept {
    const bool wasCr = st.lastWasCr;
    st.lastWasCr = (byte == '\r');
    if (byte == 0x1BU) {
        st.esc = EscState::GotEsc;
        st.csiLen = 0U;
        return LineEvent::None;
    }
    if (st.esc != EscState::Normal) {
        handleEscape(st, buf, params, byte);
        return LineEvent::None;
    }
    bool edited = false;
    switch (byte) {
        case '\r':
            params.out->write("\r\n");
            return LineEvent::Submit;
        case '\n':
            if (wasCr) {
                return LineEvent::None;
            }
            params.out->write("\r\n");
            return LineEvent::Submit;
        case 0x03U:
            params.out->write("^C\r\n");
            st.len = 0U;
            st.cursor = 0U;
            detachHistory(params);
            return LineEvent::Cancelled;
        case 0x01U:
            home(st, buf, params);
            break;
        case 0x05U:
            goEnd(st, buf, params);
            break;
        case 0x0CU:
            params.out->write("\x1b[2J\x1b[H");
            redrawLine(st, buf, params);
            break;
        case 0x0BU:
            killLine(st, buf, params);
            edited = true;
            break;
        case 0x15U:
            killToStart(st, buf, params);
            edited = true;
            break;
        case 0x17U:
            killWord(st, buf, params);
            edited = true;
            break;
        case 0x08U:
        case 0x7FU:
            backspaceAt(st, buf, params);
            edited = true;
            break;
        case 0x09U:
            edited = runCompletion(st, buf, params);
            break;
        default:
            if ((byte >= 0x20U) && (byte <= 0x7EU)) {
                insertChar(st, buf, params, static_cast<char>(byte));
                edited = true;
            }
            break;
    }
    if (edited) {
        detachHistory(params);
    }
    return LineEvent::None;
}

}  // namespace ConsoleCore::detail
