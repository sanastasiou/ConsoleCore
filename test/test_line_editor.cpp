#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "ConsoleCore/Callback.h"
#include "ConsoleCore/Config.h"
#include "ConsoleCore/History.h"
#include "ConsoleCore/LineEditor.h"
#include "ConsoleCore/Output.h"
#include "test_harness.h"

using namespace ConsoleCore;

namespace {

constexpr ConsoleConfig kLineShort = validateConfig(ConsoleConfig{
    .maxLineLength = 16U,
    .maxTokens = 4U,
    .maxCommands = 2U,
    .historyBytes = 0U,
    .historyMaxEntries = 0U,
    .maxBytesPerPoll = 16U,
    .enableLineEditing = true,
    .enableHistory = false,
    .enableTabComplete = false,
    .enableAnsiColor = true,
    .enableHelp = true,
    .enableQuotedArgs = false,
});

template <typename Editor>
void feedAll(Editor& ed, const EditParams& p, std::string_view s) noexcept {
    for (const char c : s) {
        static_cast<void>(ed.feed(static_cast<std::uint8_t>(c), p));
    }
}

[[nodiscard]] std::array<std::string_view, 8U> makeWords() noexcept {
    return {std::string_view{}, std::string_view{}, std::string_view{}, std::string_view{},
            std::string_view{}, std::string_view{}, std::string_view{}, std::string_view{}};
}

// Emits every fixed candidate that starts with the typed prefix (ignores words).
struct StubCompleter {
    std::span<const std::string_view> cands;
    void operator()(std::span<const std::string_view> words, std::string_view prefix,
                    FunctionRef<void(std::string_view)> emit) const noexcept {
        static_cast<void>(words);
        for (const std::string_view c : cands) {
            if (c.size() >= prefix.size() && c.substr(0U, prefix.size()) == prefix) {
                emit(c);
            }
        }
    }
};

[[nodiscard]] EditParams baseParams(IOutput& out) noexcept {
    EditParams p;
    p.out = &out;
    return p;
}

// Returns a fixed line from navigateUp/navigateDown so the editor-side clamp
// (recalled length vs buffer capacity) can be exercised independently of History.
struct StubRecall {
    std::string_view line;
    bool up(std::string_view, std::span<char> outBuf, std::size_t& n) const noexcept {
        n = line.size();
        for (std::size_t i = 0U; (i < n) && (i < outBuf.size()); ++i) {
            outBuf[i] = line[i];
        }
        return true;
    }
    bool down(std::span<char> outBuf, std::size_t& n) const noexcept { return up({}, outBuf, n); }
};

}  // namespace

// --- minimal reader ----------------------------------------------------------

TEST_CASE(line_editor_minimal_buffer_and_submit) {
    harness::RecordingOutput out;
    LineEditor<MinimalConfig> ed;
    const EditParams p = baseParams(out);
    feedAll(ed, p, "hi");
    CHECK(ed.line() == "hi");
    CHECK(ed.feed('\r', p) == LineEvent::Submit);
    ed.clear();
    CHECK(ed.line().empty());
    CHECK(ed.feed('a', p) == LineEvent::None);
    CHECK(ed.feed('\r', p) == LineEvent::Submit);
    CHECK(ed.feed('x', p) == LineEvent::None);
    CHECK(ed.feed('\n', p) == LineEvent::Submit);  // LF alone submits
    ed.clear();
    CHECK(ed.cursor() == 0U);

    // Backspace removes, echo "\b \b"; at empty it is a no-op.
    feedAll(ed, p, "abc");
    CHECK(ed.feed(0x7F, p) == LineEvent::None);  // DEL
    CHECK(ed.line() == "ab");
    ed.clear();
    CHECK(ed.feed(0x08, p) == LineEvent::None);  // backspace on empty
    CHECK(ed.line().empty());

    // ESC and other control bytes are safely ignored.
    feedAll(ed, p, "a");
    ed.clear();
    CHECK(ed.feed(0x1B, p) == LineEvent::None);  // ESC ignored (< 0x20)
    CHECK(ed.line().empty());
    CHECK(ed.feed(0xFF, p) == LineEvent::None);  // high byte ignored (> 0x7E)
    CHECK(ed.line().empty());
}

TEST_CASE(line_editor_minimal_crlf_suppresses_double_submit) {
    harness::RecordingOutput out;
    LineEditor<MinimalConfig> ed;
    const EditParams p = baseParams(out);
    feedAll(ed, p, "ok");
    CHECK(ed.feed('\r', p) == LineEvent::Submit);
    CHECK(ed.feed('\n', p) == LineEvent::None);  // suppressed LF right after CR
}

// --- full editor: printable, editing, cursor ---------------------------------

TEST_CASE(line_editor_full_insert_backspace_delete) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    EditParams p = baseParams(out);
    feedAll(ed, p, "ac");
    CHECK(ed.line() == "ac");
    CHECK(ed.cursor() == 2U);
    ed.clear();
    feedAll(ed, p, "abc");
    CHECK(ed.feed(0x01, p) == LineEvent::None);  // Ctrl-A home
    CHECK(ed.cursor() == 0U);
    CHECK(ed.feed('X', p) == LineEvent::None);  // insert at head
    CHECK(ed.line() == "Xabc");
    CHECK(ed.cursor() == 1U);
    CHECK(ed.feed(0x7F, p) == LineEvent::None);  // backspace removes X
    CHECK(ed.line() == "abc");

    // ESC[3~ delete-at-cursor.
    feedAll(ed, p, "\x1b[3~");
    CHECK(ed.line() == "bc");
    CHECK(ed.cursor() == 0U);
}

TEST_CASE(line_editor_full_redraw_escapes_are_pinned) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    EditParams p = baseParams(out);
    // A >= 10-char tail so writeUint must emit two digits, in the right order.
    feedAll(ed, p, "0123456789ab");
    CHECK(ed.cursor() == 12U);
    CHECK(ed.feed(0x01, p) == LineEvent::None);  // Ctrl-A home
    CHECK(ed.cursor() == 0U);

    out.clear();
    CHECK(ed.feed('X', p) == LineEvent::None);
    // "\x1b[12D" pins digit order (not "21") and back == len - cursor (not cursor == 1).
    CHECK(out.text() == "\rX0123456789ab\x1b[K\x1b[12D");
    CHECK(ed.line() == "X0123456789ab");
    CHECK(ed.cursor() == 1U);

    out.clear();
    feedAll(ed, p, "\x1b[3~");  // Delete the '0' at cursor 1: 11 chars left of the cursor
    CHECK(out.text() == "\rX123456789ab\x1b[K\x1b[11D");

    out.clear();
    CHECK(ed.feed(0x7F, p) == LineEvent::None);  // Backspace the 'X' at cursor 1
    CHECK(out.text() == "\r123456789ab\x1b[K\x1b[11D");
    CHECK(ed.line() == "123456789ab");
    CHECK(ed.cursor() == 0U);

    out.clear();
    CHECK(ed.feed(0x0B, p) == LineEvent::None);  // Ctrl-K kills the whole tail
    CHECK(out.text() == "\r\x1b[K");             // cursor == len: no cursor-left sequence at all
    CHECK(ed.line().empty());
}

TEST_CASE(line_editor_full_cursor_moves) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    EditParams p = baseParams(out);
    feedAll(ed, p, "abcd");
    CHECK(ed.cursor() == 4U);
    CHECK(ed.feed(0x05, p) == LineEvent::None);  // Ctrl-E end (no-op)
    CHECK(ed.cursor() == 4U);
    feedAll(ed, p, "\x1b[D");  // left
    CHECK(ed.cursor() == 3U);
    feedAll(ed, p, "\x1b[H");  // CSI home
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1b[D");  // left at home -> stays 0
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1b[C");  // right
    CHECK(ed.cursor() == 1U);
    feedAll(ed, p, "\x1b[1~");  // Home
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1b[4~");  // End
    CHECK(ed.cursor() == 4U);
    feedAll(ed, p, "\x1b[7~");  // Home
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1b[8~");  // End
    CHECK(ed.cursor() == 4U);
    feedAll(ed, p, "\x1bOH");  // SS3 Home
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1bOF");  // SS3 End
    CHECK(ed.cursor() == 4U);
    feedAll(ed, p, "\x1b[H");  // CSI Home (applySequence 'H')
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1b[F");  // CSI End (applySequence 'F')
    CHECK(ed.cursor() == 4U);
    feedAll(ed, p, "\x1b[C");  // Right already at end -> stays (moveRight false branch)
    CHECK(ed.cursor() == 4U);
}

TEST_CASE(line_editor_full_ss3_arrows) {
    // DECCKM application cursor keys (ESC O A/B/C/D) behave exactly like the CSI
    // finals: recall at end-of-line, cursor moves mid-line, unknown SS3 bytes ignored.
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    History<FullConfig> hist;
    CHECK(hist.push("ping"));
    CHECK(hist.push("pong"));

    auto upFn = [&](std::string_view cur, std::span<char> o, std::size_t& n) noexcept {
        return hist.navigateUp(cur, o, n);
    };
    auto downFn = [&](std::span<char> o, std::size_t& n) noexcept { return hist.navigateDown(o, n); };
    auto detachFn = [&]() noexcept { hist.detach(); };
    const HistoryHooks hooks{HistoryUpFn{upFn}, HistoryDownFn{downFn}, HistoryDetachFn{detachFn}};
    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.history = &hooks;
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "\x1bOA");  // SS3 Up -> newest "pong"
    CHECK(ed.line() == "pong");
    feedAll(ed, p, "\x1bOA");  // SS3 Up -> "ping"
    CHECK(ed.line() == "ping");
    feedAll(ed, p, "\x1bOB");  // SS3 Down -> "pong"
    CHECK(ed.line() == "pong");

    feedAll(ed, p, "\x1bOH");  // SS3 Home -> cursor 0, line unchanged
    CHECK(ed.cursor() == 0U);
    CHECK(ed.line() == "pong");
    feedAll(ed, p, "\x1bOC");  // SS3 Right -> mid-line cursor 1
    CHECK(ed.cursor() == 1U);
    feedAll(ed, p, "\x1bOD");  // SS3 Left -> back to 0
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1bOD");  // SS3 Left at home -> stays 0
    CHECK(ed.cursor() == 0U);

    feedAll(ed, p, "\x1bOQ");  // unknown SS3 byte -> ignored, state resets
    CHECK(ed.cursor() == 0U);
    CHECK(ed.line() == "pong");
    CHECK(ed.feed('x', p) == LineEvent::None);  // editor is alive: the byte inserts
    CHECK(ed.line() == "xpong");
    CHECK(ed.cursor() == 1U);
}

TEST_CASE(line_editor_full_kill_line_word_and_ctrl) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    EditParams p = baseParams(out);

    feedAll(ed, p, "abc");
    CHECK(ed.feed(0x0B, p) == LineEvent::None);  // Ctrl-K at end: no change
    CHECK(ed.line() == "abc");
    CHECK(ed.feed(0x01, p) == LineEvent::None);  // home
    CHECK(ed.feed(0x0B, p) == LineEvent::None);  // Ctrl-K kills to end
    CHECK(ed.line().empty());

    feedAll(ed, p, "abcd");
    feedAll(ed, p, "\x1b[D\x1b[D");              // cursor back to 2
    CHECK(ed.feed(0x15, p) == LineEvent::None);  // Ctrl-U kills [0..2)
    CHECK(ed.line() == "cd");
    CHECK(ed.cursor() == 0U);

    ed.clear();
    CHECK(ed.feed(0x17, p) == LineEvent::None);  // Ctrl-W on empty: no-op
    CHECK(ed.line().empty());
    feedAll(ed, p, "hello world");
    CHECK(ed.feed(0x17, p) == LineEvent::None);  // kill word
    CHECK(ed.line() == "hello ");
    CHECK(ed.feed(0x17, p) == LineEvent::None);  // kill "hello "
    CHECK(ed.line().empty());
}

TEST_CASE(line_editor_full_ctrl_c_and_ctrl_l) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    EditParams p = baseParams(out);
    feedAll(ed, p, "abc");
    out.clear();
    CHECK(ed.feed(0x03, p) == LineEvent::Cancelled);  // Ctrl-C
    CHECK(ed.line().empty());
    CHECK(out.text().find("^C\r\n") != std::string_view::npos);

    feedAll(ed, p, "abc");
    out.clear();
    CHECK(ed.feed(0x0C, p) == LineEvent::None);  // Ctrl-L clears screen + redraws
    CHECK(out.text().find("\x1b[2J\x1b[H") != std::string_view::npos);
    CHECK(ed.line() == "abc");
}

TEST_CASE(line_editor_full_crlf_and_lf) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const EditParams p = baseParams(out);
    feedAll(ed, p, "go");
    CHECK(ed.feed('\r', p) == LineEvent::Submit);
    CHECK(ed.feed('\n', p) == LineEvent::None);  // CRLF: LF suppressed
    ed.clear();
    CHECK(ed.feed('y', p) == LineEvent::None);
    CHECK(ed.feed('\n', p) == LineEvent::Submit);  // LF alone submits
}

// --- escape parser hardening -------------------------------------------------

TEST_CASE(line_editor_escape_parser_edges) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const EditParams p = baseParams(out);  // history/complete null -> recall/completion are no-ops
    feedAll(ed, p, "xy");
    // Unknown CSI final (ESC[Z) must not hang: parser returns to Normal.
    feedAll(ed, p, "\x1b[Z");
    feedAll(ed, p, "z");
    CHECK(ed.line() == "xyz");
    // Empty-number '~' and unknown number '~' do nothing.
    feedAll(ed, p, "\x1b[~\x1b[5~");
    CHECK(ed.line() == "xyz");
    // Control byte inside CSI aborts the sequence.
    feedAll(ed, p, "\x1b[\x07");
    feedAll(ed, p, "w");
    CHECK(ed.line() == "xyzw");
    // CSI parameter overflow (9 params) enters DiscardCsi, swallows more, ends on final.
    feedAll(ed, p, "\x1b[123456789012A");
    CHECK(ed.line() == "xyzw");  // discarded, buffer intact
    // ESC then a bare letter (GotEsc else-branch) cancels.
    feedAll(ed, p,
            "\x1b"
            "A");
    feedAll(ed, p, "!");
    CHECK(ed.line() == "xyzw!");
    // SS3 with an unrecognised final just returns to Normal.
    feedAll(ed, p, "\x1bOZ");
    feedAll(ed, p, "?");
    CHECK(ed.line() == "xyzw!?");
}

TEST_CASE(line_editor_csi_tilde_rejects_multi_digit_codes) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const EditParams p = baseParams(out);
    feedAll(ed, p, "hello");
    CHECK(ed.cursor() == 5U);
    // F5 "ESC[15~", F6 "ESC[17~" and "ESC[31~" are function keys, not the Home / End /
    // Delete codes, so none of them may move the cursor or drop the 'o'. Same for an
    // empty parameter ("ESC[~"). Reading the first digit alone would Home on 15~.
    feedAll(ed, p, "\x1b[15~\x1b[17~\x1b[31~\x1b[~");
    CHECK(ed.cursor() == 5U);
    CHECK(ed.line() == "hello");
    // Single-digit codes still work, so the guard rejects the number and not the final byte.
    feedAll(ed, p, "\x1b[1~");
    CHECK(ed.cursor() == 0U);
    feedAll(ed, p, "\x1b[4~");
    CHECK(ed.cursor() == 5U);
}

// --- Tab completion ----------------------------------------------------------

TEST_CASE(line_editor_tab_single_match_appends_space) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const std::array<std::string_view, 4U> cands{"--verbose", "--version", "--verylong-option", "--help"};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "--h");
    CHECK(ed.feed(0x09, p) == LineEvent::None);  // Tab
    CHECK(ed.line() == "--help ");
}

TEST_CASE(line_editor_tab_extends_common_prefix) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const std::array<std::string_view, 4U> cands{"--verbose", "--version", "--verylong-option", "--help"};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "--ve");
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "--ver");  // --verbose / --version / --verylong share "--ver"
}

TEST_CASE(line_editor_tab_ambiguous_lists_candidates) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const std::array<std::string_view, 4U> cands{"--verbose", "--version", "--verylong-option", "--help"};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{charScratch};

    // Three candidates sharing exactly the prefix -> listing (last row partial, col != 0).
    feedAll(ed, p, "--ver");
    out.clear();
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "--ver");  // ambiguous: line unchanged
    CHECK(out.text().find("--verbose") != std::string_view::npos);

    // Four candidates filling the row exactly -> listing with no trailing partial row (col == 0).
    ed.clear();
    feedAll(ed, p, "--");
    out.clear();
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "--");
    CHECK(out.text().find("--help") != std::string_view::npos);
}

TEST_CASE(line_editor_tab_no_match_and_null_complete) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const std::array<std::string_view, 1U> cands{"--verbose"};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "--zzz");
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "--zzz");  // no candidates -> unchanged

    // Multi-word line: completed words are split, prefix is the last token.
    ed.clear();
    feedAll(ed, p, "net --ver");
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "net --verbose ");

    // Tab with no completion source is ignored.
    ed.clear();
    EditParams bare = baseParams(out);
    feedAll(ed, bare, "ab");
    CHECK(ed.feed(0x09, bare) == LineEvent::None);
    CHECK(ed.line() == "ab");
}

// --- history integration -----------------------------------------------------

TEST_CASE(line_editor_history_navigation_and_detach) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    History<FullConfig> hist;
    CHECK(hist.push("ping"));
    CHECK(hist.push("pong"));

    auto upFn = [&](std::string_view cur, std::span<char> o, std::size_t& n) noexcept {
        return hist.navigateUp(cur, o, n);
    };
    auto downFn = [&](std::span<char> o, std::size_t& n) noexcept { return hist.navigateDown(o, n); };
    auto detachFn = [&]() noexcept { hist.detach(); };
    const HistoryHooks hooks{HistoryUpFn{upFn}, HistoryDownFn{downFn}, HistoryDetachFn{detachFn}};

    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.history = &hooks;
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "\x1b[B");  // Down before any Up -> navigateDown returns false, no-op
    CHECK(ed.line().empty());
    feedAll(ed, p, "\x1b[A");  // Up -> newest "pong"
    CHECK(ed.line() == "pong");
    CHECK(hist.isNavigating());
    feedAll(ed, p, "\x1b[A");  // Up -> "ping"
    CHECK(ed.line() == "ping");
    feedAll(ed, p, "\x1b[A");  // Up at oldest -> unchanged
    CHECK(ed.line() == "ping");
    feedAll(ed, p, "\x1b[B");  // Down -> "pong"
    CHECK(ed.line() == "pong");
    feedAll(ed, p, "\x1b[B");  // Down -> draft (was empty at first Up)
    CHECK(ed.line().empty());
    CHECK(!hist.isNavigating());

    // Editing while navigating detaches history.
    feedAll(ed, p, "\x1b[A");  // Up -> "pong"
    CHECK(hist.isNavigating());
    CHECK(ed.feed('X', p) == LineEvent::None);  // editing -> detach
    CHECK(!hist.isNavigating());
}

TEST_CASE(line_editor_ctrl_c_detaches_history) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    History<FullConfig> hist;
    CHECK(hist.push("one"));
    CHECK(hist.push("two"));

    auto upFn = [&](std::string_view cur, std::span<char> o, std::size_t& n) noexcept {
        return hist.navigateUp(cur, o, n);
    };
    auto downFn = [&](std::span<char> o, std::size_t& n) noexcept { return hist.navigateDown(o, n); };
    auto detachFn = [&]() noexcept { hist.detach(); };
    const HistoryHooks hooks{HistoryUpFn{upFn}, HistoryDownFn{downFn}, HistoryDetachFn{detachFn}};

    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.history = &hooks;
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "\x1b[A");  // Up -> newest "two"
    CHECK(ed.line() == "two");
    CHECK(hist.isNavigating());
    CHECK(ed.feed(0x03U, p) == LineEvent::Cancelled);  // Ctrl-C must detach the navigation
    CHECK(ed.line().empty());
    CHECK(!hist.isNavigating());
    feedAll(ed, p, "\x1b[A");  // Up again -> still the newest entry, not the older one
    CHECK(ed.line() == "two");
    feedAll(ed, p, "\x1b[B");  // Down past the newest: the empty draft returns (exercises navigateDown)
    CHECK(ed.line().empty());
    CHECK(!hist.isNavigating());
}

TEST_CASE(line_editor_delete_detaches_history) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    History<FullConfig> hist;
    CHECK(hist.push("one"));
    CHECK(hist.push("two"));

    auto upFn = [&](std::string_view cur, std::span<char> o, std::size_t& n) noexcept {
        return hist.navigateUp(cur, o, n);
    };
    auto downFn = [&](std::span<char> o, std::size_t& n) noexcept { return hist.navigateDown(o, n); };
    auto detachFn = [&]() noexcept { hist.detach(); };
    const HistoryHooks hooks{HistoryUpFn{upFn}, HistoryDownFn{downFn}, HistoryDetachFn{detachFn}};

    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.history = &hooks;
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "\x1b[A");  // Up -> newest "two"
    CHECK(ed.line() == "two");
    CHECK(hist.isNavigating());
    feedAll(ed, p, "\x1b[D");  // Left -> cursor before the 'o'
    CHECK(ed.cursor() == 2U);
    feedAll(ed, p, "\x1b[3~");  // Delete edits the recalled line -> detach
    CHECK(ed.line() == "tw");
    CHECK(ed.cursor() == 2U);
    CHECK(!hist.isNavigating());
    feedAll(ed, p, "\x1b[A");  // Up after the edit restarts at the newest entry, not "one"
    CHECK(ed.line() == "two");
    feedAll(ed, p, "\x1b[B");  // Down gives the edited line back as the draft, and navigation ends
    CHECK(ed.line() == "tw");
    CHECK(!hist.isNavigating());
}

TEST_CASE(line_editor_tab_completion_detaches_history) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    History<FullConfig> hist;
    CHECK(hist.push("alpha"));
    CHECK(hist.push("st"));

    auto upFn = [&](std::string_view cur, std::span<char> o, std::size_t& n) noexcept {
        return hist.navigateUp(cur, o, n);
    };
    auto downFn = [&](std::span<char> o, std::size_t& n) noexcept { return hist.navigateDown(o, n); };
    auto detachFn = [&]() noexcept { hist.detach(); };
    const std::array<std::string_view, 1U> cands{"status"};
    const StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    const HistoryHooks hooks{HistoryUpFn{upFn}, HistoryDownFn{downFn}, HistoryDetachFn{detachFn}};

    auto words = makeWords();
    std::array<char, 128U> charScratch{};
    EditParams p = baseParams(out);
    p.history = &hooks;
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{charScratch};

    feedAll(ed, p, "\x1b[A");  // Up -> newest "st"
    CHECK(ed.line() == "st");
    CHECK(hist.isNavigating());
    CHECK(ed.feed(0x09U, p) == LineEvent::None);  // Tab completes to "status " -> the edit detaches
    CHECK(ed.line() == "status ");
    CHECK(!hist.isNavigating());
    feedAll(ed, p, "\x1b[A");  // Up restarts at the newest entry, not "alpha"
    CHECK(ed.line() == "st");
    feedAll(ed, p, "\x1b[B");  // Down gives the completed line back as the draft, and navigation ends
    CHECK(ed.line() == "status ");
    CHECK(!hist.isNavigating());
}

TEST_CASE(line_editor_full_overflow_clamps_at_capacity) {
    harness::RecordingOutput out;
    LineEditor<kLineShort> ed;  // maxLineLength 16
    EditParams p = baseParams(out);
    feedAll(ed, p, "0123456789abcdef");  // exactly 16
    CHECK(ed.line().size() == 16U);
    CHECK(ed.feed('Z', p) == LineEvent::None);  // no room -> ignored
    CHECK(ed.line().size() == 16U);
    ed.clear();
    CHECK(ed.line().empty());
    CHECK(ed.cursor() == 0U);
}

TEST_CASE(line_editor_bare_recalls_and_midline_edits) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    std::array<char, 128U> cs{};
    const EditParams p = baseParams(out);  // history/complete null
    static_cast<void>(cs);

    feedAll(ed, p, "\x1b[A\x1b[B");  // recall on a history-less backend: no-op
    CHECK(ed.line().empty());

    CHECK(ed.feed(0x08, p) == LineEvent::None);  // backspace at column 0
    CHECK(ed.line().empty());

    feedAll(ed, p, "abc");
    CHECK(ed.feed(0x7F, p) == LineEvent::None);  // backspace removes 'c'
    CHECK(ed.line() == "ab");
    feedAll(ed, p, "\x1b[3~");  // delete at end (cursor == len): no-op
    CHECK(ed.line() == "ab");

    CHECK(ed.feed(0x04, p) == LineEvent::None);  // unmapped control byte (< 0x20) ignored
    CHECK(ed.line() == "ab");
    CHECK(ed.feed(0xFF, p) == LineEvent::None);  // high byte (> 0x7E) ignored
    CHECK(ed.line() == "ab");

    ed.clear();
    feedAll(ed, p, "ab cd ef");
    feedAll(ed, p, "\x1b[D\x1b[D");              // cursor to 6
    CHECK(ed.feed(0x17, p) == LineEvent::None);  // Ctrl-W kills " cd", tail "ef" shifts left
    CHECK(ed.line() == "ab ef");
}

TEST_CASE(line_editor_minimal_overflow_clamps) {
    harness::RecordingOutput out;
    LineEditor<MinimalConfig> ed;
    const EditParams p = baseParams(out);
    for (int i = 0; i < 96; ++i) {  // fill the 96-byte minimal buffer
        static_cast<void>(ed.feed('x', p));
    }
    CHECK(ed.line().size() == 96U);
    CHECK(ed.feed('y', p) == LineEvent::None);  // no room -> ignored
    CHECK(ed.line().size() == 96U);
}

TEST_CASE(line_editor_completion_midline_keeps_tail) {
    harness::RecordingOutput out;
    const std::array<std::string_view, 1U> cands{"--verbose"};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> cs{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{cs};

    LineEditor<FullConfig> ed;
    feedAll(ed, p, "run --verb tail");
    feedAll(ed, p, "\x1b[D\x1b[D\x1b[D\x1b[D\x1b[D");  // cursor just after "--verb"
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "run --verbose tail");  // tail after the cursor is preserved
}

TEST_CASE(line_editor_completion_smallcap_clamps) {
    harness::RecordingOutput out;
    const std::array<std::string_view, 1U> cands{"--verylongoptionname"};  // 20 chars, buffer is 16
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    std::array<std::string_view, 4U> words{};
    std::array<char, 16U> cs{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{cs};

    LineEditor<kLineShort> ed;
    feedAll(ed, p, "xxxx --v y");
    feedAll(ed, p, "\x1b[D\x1b[D");  // cursor just after "--v", tail " y"
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line().size() == 16U);  // replacement and tail both clamped to capacity
}

TEST_CASE(line_editor_completion_candidate_is_prefix) {
    harness::RecordingOutput out;
    // The second candidate ("--verb") is a strict prefix of the first ("--verbose"), so the
    // LCP shrink exits via the "candidate exhausted" condition.
    const std::array<std::string_view, 2U> cands{"--verbose", "--verb"};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> cs{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{cs};

    LineEditor<FullConfig> ed;
    feedAll(ed, p, "--verb");
    CHECK(ed.feed(0x09, p) == LineEvent::None);
    CHECK(ed.line() == "--verb");  // lcp == prefix -> ambiguous listing, buffer unchanged
}

TEST_CASE(line_editor_completion_wide_columns) {
    harness::RecordingOutput out;
    std::array<char, 80U> b1{};
    std::array<char, 80U> b2{};
    b1[0] = 'p';
    b2[0] = 'p';
    for (std::size_t i = 1U; i < 80U; ++i) {
        b1[i] = 'a';
        b2[i] = 'b';
    }
    const std::array<std::string_view, 2U> cands{std::string_view{b1.data(), b1.size()},
                                                 std::string_view{b2.data(), b2.size()}};
    StubCompleter comp{std::span<const std::string_view>{cands}};
    const CompleteHooks ch{CompleteEnumerateFn{comp}};
    auto words = makeWords();
    std::array<char, 128U> cs{};
    EditParams p = baseParams(out);
    p.complete = &ch;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{cs};

    LineEditor<FullConfig> ed;
    feedAll(ed, p, "p");
    CHECK(ed.feed(0x09, p) == LineEvent::None);  // two 80-char candidates -> colWidth > 80 -> cols clamp to 1
    CHECK(ed.line() == "p");
}

TEST_CASE(line_editor_recall_clamped_to_buffer) {
    harness::RecordingOutput out;
    const StubRecall rec{std::string_view{"0123456789ABCDEFGH"}};  // 18 chars, buffer is 16
    auto upFn = [&](std::string_view cur, std::span<char> o, std::size_t& n) noexcept { return rec.up(cur, o, n); };
    auto downFn = [&](std::span<char> o, std::size_t& n) noexcept { return rec.down(o, n); };
    auto detachFn = [&]() noexcept {};
    const HistoryHooks hooks{HistoryUpFn{upFn}, HistoryDownFn{downFn}, HistoryDetachFn{detachFn}};
    std::array<char, 20U> cs{};
    EditParams p = baseParams(out);
    p.history = &hooks;
    p.charScratch = std::span<char>{cs};

    LineEditor<kLineShort> ed;
    feedAll(ed, p, "\x1b[A");  // Up: recalled 18 chars clamped to 16
    CHECK(ed.line().size() == 16U);
    feedAll(ed, p, "\x1b[B");  // Down: also clamped
    CHECK(ed.line().size() == 16U);
    CHECK(ed.feed('z', p) == LineEvent::None);  // edit while navigating -> history detach fires
    CHECK(ed.line().size() == 16U);
}

// --- completion edges: tabs, the word cap, the buffer limit, a non-CSI byte ---

TEST_CASE(line_editor_completion_ignores_tabs_and_more_words_than_scratch) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const std::array<std::string_view, 2U> cands{std::string_view{"xylophone"}, std::string_view{"xray"}};
    const StubCompleter completer{std::span<const std::string_view>{cands}};
    const CompleteHooks hooks{CompleteEnumerateFn{completer}};
    auto words = makeWords();
    std::array<char, FullConfig.maxLineLength> scratch{};
    EditParams p = baseParams(out);
    p.complete = &hooks;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{scratch};
    feedAll(ed, p, "x");
    static_cast<void>(ed.feed(0x09U, p));
    CHECK(ed.line() == "x");  // two candidates match, nothing is unique
    // More completed words than wordScratch holds: the split stops at the cap.
    ed.clear();
    out.clear();
    feedAll(ed, p, "w1 w2 w3 w4 w5 w6 w7 w8 w9 xyl");
    static_cast<void>(ed.feed(0x09U, p));
    CHECK(ed.line() == "w1 w2 w3 w4 w5 w6 w7 w8 w9 xylophone ");
}

TEST_CASE(line_editor_completion_wider_than_the_scratch_still_fits) {
    harness::RecordingOutput out;
    // A 20-char candidate against a 16-byte line: the splice clamps to the capacity and
    // the tail moves, so both `replLen > cap - start` and `dest + tail > cap` are taken.
    constexpr ConsoleConfig kNarrow = validateConfig(ConsoleConfig{.maxLineLength = 16U,
                                                                   .maxTokens = 4U,
                                                                   .maxCommands = 2U,
                                                                   .historyBytes = 0U,
                                                                   .historyMaxEntries = 0U,
                                                                   .maxBytesPerPoll = 16U,
                                                                   .enableLineEditing = true,
                                                                   .enableHistory = false,
                                                                   .enableTabComplete = true});
    LineEditor<kNarrow> ed;
    const std::array<std::string_view, 1U> cands{std::string_view{"abcdefghijklmnopqrst"}};
    const StubCompleter completer{std::span<const std::string_view>{cands}};
    const CompleteHooks hooks{CompleteEnumerateFn{completer}};
    auto words = makeWords();
    std::array<char, 16U> scratch{};
    EditParams p = baseParams(out);
    p.complete = &hooks;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{scratch};
    feedAll(ed, p, "ab c");
    static_cast<void>(ed.feed(0x1BU, p));  // ESC [ D: the cursor leaves the line end,
    static_cast<void>(ed.feed('[', p));
    static_cast<void>(ed.feed('D', p));
    feedAll(ed, p, "d");  // so a tail exists after the word being completed
    static_cast<void>(ed.feed(0x1BU, p));
    static_cast<void>(ed.feed('[', p));
    static_cast<void>(ed.feed('D', p));
    static_cast<void>(ed.feed(0x09U, p));  // Tab: 13 chars fit, the tail 'd' is dropped
    CHECK(ed.line() == "ab abcdefghijklm");
}

TEST_CASE(line_editor_completion_at_the_buffer_limit_omits_the_trailing_space) {
    harness::RecordingOutput out;
    LineEditor<FullConfig> ed;
    const std::array<std::string_view, 1U> cands{std::string_view{"visiblecandidate"}};
    const StubCompleter completer{std::span<const std::string_view>{cands}};
    const CompleteHooks hooks{CompleteEnumerateFn{completer}};
    auto words = makeWords();
    std::array<char, FullConfig.maxLineLength> scratch{};
    EditParams p = baseParams(out);
    p.complete = &hooks;
    p.wordScratch = std::span<std::string_view>{words};
    p.charScratch = std::span<char>{scratch};
    std::string head(FullConfig.maxLineLength - 2U, 'a');
    head += " v";  // a space keeps prefixStart at the last byte of a full buffer
    feedAll(ed, p, head);
    CHECK(ed.line().size() == FullConfig.maxLineLength);
    static_cast<void>(ed.feed(0x09U, p));
    CHECK(ed.line().size() == FullConfig.maxLineLength);  // clamped, no room for a space
    CHECK(ed.line().ends_with("v"));
    // A byte above the CSI final range ends the escape sequence.
    ed.clear();
    static_cast<void>(ed.feed(0x1BU, p));
    static_cast<void>(ed.feed('[', p));
    static_cast<void>(ed.feed(0x7FU, p));
    static_cast<void>(ed.feed('h', p));
    CHECK(ed.line() == "h");
}
