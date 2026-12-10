#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "ConsoleCore/Command.h"
#include "ConsoleCore/Config.h"
#include "ConsoleCore/Console.h"
#include "ConsoleCore/LineEditor.h"
#include "ConsoleCore/Output.h"
#include "ConsoleCore/Validators.h"
#include "test_harness.h"

namespace {

using namespace ConsoleCore;
using harness::RecordingOutput;

// Line editing and Tab on, but no history, no help and no quote handling: the
// last combination of console flags (and the only one with help disabled).
constexpr ConsoleConfig kNoHistoryConfig{
    .maxLineLength = 32U,
    .maxTokens = 4U,
    .maxCommands = 3U,
    .historyBytes = 0U,
    .historyMaxEntries = 0U,
    .callbackInlineBytes = 0U,
    .maxBytesPerPoll = 4U,
    .enableLineEditing = true,
    .enableHistory = false,
    .enableTabComplete = true,
    .enableAnsiColor = false,
    .enableHelp = false,
    .enableQuotedArgs = false,
};

// Plain tokenizer (no quoted args) with history on: the only config that runs
// Console::execute's history-scratch branch, where `history` decodes its entries.
constexpr ConsoleConfig kPlainHistoryConfig = validateConfig(ConsoleConfig{
    .maxLineLength = 32U,
    .maxTokens = 4U,
    .maxCommands = 3U,
    .historyBytes = 64U,
    .historyMaxEntries = 4U,
    .callbackInlineBytes = 0U,
    .maxBytesPerPoll = 4U,
    .enableLineEditing = false,
    .enableHistory = true,
    .enableTabComplete = false,
    .enableAnsiColor = false,
    .enableHelp = true,
    .enableQuotedArgs = false,
});

struct Device {
    std::uint16_t port{80U};
    std::int32_t rpm{0};

    void setRpm(std::int32_t value) noexcept { rpm = value; }
    void clearRpm() noexcept { rpm = 0; }
};

// One shared stateless handler: every registration-only entry (the twelve fillers
// and both name-clash fixtures) is therefore the SAME Command<void (*)()>
// instantiation, and dispatching one of them covers all of them.
void fill() noexcept {}

// A transparent command table: one slot holds both commands.
constexpr auto kPlain =
    CommandSet(Cmd("status", "Show status", Args(), [](OutputWriter& out) { out.println("status ok"); }),
               Cmd("ping", "Ping", Args(Int<std::uint8_t>("n")),
                   [](OutputWriter& out, std::uint8_t n) { out.println("ping ", n); }));

// A table with a member binding and a member handler: needs one context object.
constexpr auto kDev = CommandSet(
    Group("dev", "Device tools", Bind("port", "TCP port", &Device::port, Int<std::uint16_t>("port").range(1, 65535)),
          Cmd("rpm", "Set rpm", Args(Int<std::int32_t>("rpm").range(-6000, 6000)), &Device::setRpm)),
    Cmd("halt", "Stop", Args(), &Device::clearRpm));

// A direct (non-table) group: matched by its own name.
constexpr auto kNetGroup =
    Group("net", "Network",
          Cmd("ip", "Set ip", Args(IPv4("addr")), [](OutputWriter& out, IPv4Addr addr) { out.println("ip ", addr); }));

inline std::int32_t gFlag{0};
inline constexpr auto kFlagBind = Bind("flag", "A flag", &gFlag, Int<std::int32_t>("n"));

constexpr auto kHistoryGroup = Group("history", "Custom history", Cmd("x", "X", Args(), &fill));
constexpr auto kHelpGroup = Group("help", "Custom help", Cmd("y", "Y", Args(), &fill));
constexpr auto kDevClash = Cmd("dev", "Clashes with the group child", Args(), &fill);
constexpr auto kNetClash = Cmd("net", "Clashes with a direct entry", Args(), &fill);

// Twelve fillers fill MinimalConfig.maxCommands exactly; the thirteenth is rejected.
constexpr auto kA = Cmd("a", "A", Args(), &fill);
constexpr auto kB = Cmd("b", "B", Args(), &fill);
constexpr auto kC = Cmd("c", "C", Args(), &fill);
constexpr auto kD = Cmd("d", "D", Args(), &fill);
constexpr auto kE = Cmd("e", "E", Args(), &fill);
constexpr auto kF = Cmd("f", "F", Args(), &fill);
constexpr auto kG = Cmd("g", "G", Args(), &fill);
constexpr auto kH = Cmd("h", "H", Args(), &fill);
constexpr auto kI = Cmd("i", "I", Args(), &fill);
constexpr auto kJ = Cmd("j", "J", Args(), &fill);
constexpr auto kK = Cmd("k", "K", Args(), &fill);
constexpr auto kL = Cmd("l", "L", Args(), &fill);
constexpr auto kM = Cmd("m", "M", Args(), &fill);

// A transparent table whose second child reuses a taken name: the whole table is refused.
constexpr auto kTableClash = CommandSet(Cmd("q", "Q", Args(), &fill), kM);

class QueueInput final : public IInput {
public:
    explicit QueueInput(std::string_view data) noexcept : data_{data} {}

    [[nodiscard]] std::int16_t readByte() noexcept override {
        if (index_ >= data_.size()) {
            return -1;
        }
        return static_cast<std::int16_t>(static_cast<std::uint8_t>(data_[index_++]));
    }

private:
    std::string_view data_;
    std::size_t index_{0U};
};

[[nodiscard]] std::string drained(RecordingOutput& out) noexcept {
    std::string text{out.text()};
    out.clear();
    return text;
}

// Collects consoleEnumerate candidates as a comma-separated string (empty means "no
// candidates", which Tab-level probing cannot distinguish from "one full match").
struct CandidateSink {
    mutable std::string text;
    void operator()(std::string_view name) const noexcept {
        text += name;
        text += ',';
    }
};

// Two escaped tokens that unescape to exactly 8 bytes each: with a 16-byte scratch they
// fit only while `used` advances by the unescaped size of escaped tokens and by nothing
// else.
constexpr auto kPair =
    Cmd("p", "P", Args(Str("a"), Str("b")),
        [](OutputWriter& out, std::string_view a, std::string_view b) { out.println("p ", a, " ", b); });

template <ConsoleConfig Cfg>
void type(Console<Cfg>& console, std::string_view line) noexcept {
    for (const char c : line) {
        console.feed(static_cast<std::uint8_t>(c));
    }
}

}  // namespace

TEST_CASE(console_sizes_fit_the_32_bit_budgets) {
    // The budget expression is only meaningful with 4-byte pointers; the ESP32
    // probes assert the same limits unconditionally.
    static_assert((sizeof(void*) != 4U) || (sizeof(Console<MinimalConfig>) <= 256U));
    static_assert((sizeof(void*) != 4U) || (sizeof(Console<FullConfig>) <= 1024U));
    static_assert((sizeof(void*) != 4U) || (sizeof(Console<kNoHistoryConfig>) <= 256U));
    static_assert(sizeof(Console<FullConfig>) > sizeof(Console<MinimalConfig>));
    static_assert(alignof(Console<MinimalConfig>) <= alignof(void*));
    CHECK(Console<FullConfig>::kConfig.maxCommands == 24U);
    CHECK(Console<MinimalConfig>::kConfig.historyBytes == 0U);
}

TEST_CASE(console_prompt_is_clamped_and_only_coloured_when_enabled) {
    RecordingOutput out;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.prompt() == "> ");
    std::array<char, 300U> longPrompt{};
    longPrompt.fill('x');
    const std::string_view tooLong{longPrompt.data(), longPrompt.size()};
    console.setPrompt(tooLong);
    CHECK(console.prompt().size() == 255U);
    console.printPrompt();
    CHECK(drained(out).size() == 264U);  // the colour frame plus 255 prompt bytes

    Console<MinimalConfig> plain{tooLong};
    plain.setOutput(out);
    plain.printPrompt();
    const std::string minimal{drained(out)};
    CHECK(minimal.size() == 255U);                     // no frame at all
    CHECK(minimal.find('\x1b') == std::string::npos);  // proof: zero escape bytes
    Console<FullConfig> colour{"> "};
    colour.setOutput(out);
    colour.printPrompt();
    CHECK(drained(out) == "\x1b[36m> \x1b[0m");
}

TEST_CASE(console_without_transport_is_safe) {
    Console<FullConfig> console;
    CHECK(console.poll() == 0U);
    console.feed('x');
    console.feed('\r');  // completes a line with no output attached
    CHECK(console.execute("status") == Status::NotFound);
    CHECK(console.execute("   ") == Status::Ok);
    Console<MinimalConfig> plain;
    plain.feed('y');
    plain.feed('\r');
    CHECK(plain.poll() == 0U);
    Console<kNoHistoryConfig> tiny;
    tiny.feed('\r');
    CHECK(tiny.poll() == 0U);
}

TEST_CASE(console_registers_every_entry_kind) {
    Device device;
    RecordingOutput out;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.add(kDev, device));
    CHECK(console.add(kNetGroup));
    CHECK(console.add(kA));
    CHECK(console.add(kFlagBind));
    CHECK(console.entryCount() == 5U);
    CHECK(console.execute("ping 3") == Status::Ok);
    CHECK(drained(out) == "ping 3\r\n");
    CHECK(console.execute("status") == Status::Ok);
    CHECK(drained(out) == "status ok\r\n");
    CHECK(console.execute("dev port 443") == Status::Ok);
    CHECK((drained(out) == "port = 443\r\n") && (device.port == 443U));
    CHECK(console.execute("dev rpm 1500") == Status::Ok);
    static_cast<void>(drained(out));
    CHECK((device.rpm == 1500));
    CHECK(console.execute("flag 7") == Status::Ok);
    CHECK((drained(out) == "flag = 7\r\n") && (gFlag == 7));
    CHECK(console.execute("net ip 10.0.0.1") == Status::Ok);
    CHECK(drained(out) == "ip 10.0.0.1\r\n");
    CHECK(console.execute("halt") == Status::Ok);
    CHECK((device.rpm == 0) && drained(out).empty());
    CHECK(console.execute("a") == Status::Ok);
    CHECK(drained(out).empty());
}

TEST_CASE(console_rejects_overflow_duplicate_and_reserved_names) {
    RecordingOutput out;
    Console<MinimalConfig> console;  // MinimalConfig: maxCommands == 12, no history
    console.setOutput(out);
    CHECK(console.add(kA));
    CHECK(console.add(kB));
    CHECK(console.add(kC));
    CHECK(console.add(kD));
    CHECK(console.add(kE));
    CHECK(console.add(kF));
    CHECK(console.add(kG));
    CHECK(console.add(kH));
    CHECK(console.add(kI));
    CHECK(console.add(kJ));
    CHECK(console.add(kK));
    CHECK(console.add(kL));
    CHECK(!console.add(kM));  // the table is full
    CHECK(console.entryCount() == 12U);
    CHECK(console.execute("a") == Status::Ok);  // registered fillers answer
    CHECK(console.execute("help l") == Status::Ok);
    static_cast<void>(drained(out));

    // Without history, `history` is a free name; `help` stays reserved.
    Console<MinimalConfig> named;
    named.setOutput(out);
    CHECK(named.add(kHistoryGroup));
    CHECK(!named.add(kHelpGroup));
    CHECK(named.execute("history x") == Status::Ok);         // the custom history group dispatches
    CHECK(named.execute("history") == Status::InvalidArgs);  // the group needs its subcommand
    static_cast<void>(drained(out));
    CHECK(named.add(kHelpGroup) == false);  // still reserved

    Device device;
    Console<FullConfig> full;
    CHECK(full.add(kDev, device));
    CHECK(!full.add(kHistoryGroup));  // FullConfig has the history built-in
    CHECK(!full.add(kDevClash));      // a direct entry named after a registered table child
    CHECK(full.add(kNetGroup));
    CHECK(!full.add(kNetClash));  // and after a registered direct entry
    CHECK(full.entryCount() == 2U);

    Console<FullConfig> taken;
    CHECK(taken.add(kM));             // a direct entry named "m"
    CHECK(!taken.add(kTableClash));   // a transparent table holding that name as a child
    CHECK(taken.entryCount() == 1U);  // the refused table took no slot
    CHECK(taken.execute("q") == Status::NotFound);
}

TEST_CASE(console_help_lists_the_flattened_top_level) {
    RecordingOutput out;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.add(kNetGroup));
    CHECK(console.add(kFlagBind));
    CHECK(console.execute("help") == Status::Ok);
    const std::string table{drained(out)};
    CHECK(table.find("  status   Show status\r\n") != std::string::npos);
    CHECK(table.find("  net      Network\r\n") != std::string::npos);
    CHECK(table.find("  flag     A flag\r\n") != std::string::npos);
    CHECK(table.find("  help     List commands") != std::string::npos);
    CHECK(table.find("  history  Show or clear history") != std::string::npos);
}

TEST_CASE(console_help_for_one_command_and_one_subcommand) {
    RecordingOutput out;
    Device device;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.add(kNetGroup));
    CHECK(console.add(kDev, device));
    CHECK(console.add(kFlagBind));
    CHECK(console.execute("help net") == Status::Ok);
    CHECK(drained(out) == "net - Network\r\n  ip  Set ip\r\n");
    CHECK(console.execute("help net ip") == Status::Ok);
    CHECK(drained(out) == "usage: net ip <addr:ipv4>\r\n  Set ip\r\n");
    CHECK(console.execute("help status") == Status::Ok);
    CHECK(drained(out) == "usage: status\r\n  Show status\r\n");
    CHECK(console.execute("help ping") == Status::Ok);
    CHECK(drained(out) == "usage: ping <n:int>\r\n  Ping\r\n");
    CHECK(console.execute("help dev rpm") == Status::Ok);
    CHECK(drained(out) == "usage: dev rpm <rpm:int -6000..6000>\r\n  Set rpm\r\n");
    CHECK(console.execute("help halt") == Status::Ok);  // a zero-arg member command's arity probe
    CHECK(drained(out) == "usage: halt\r\n  Stop\r\n");
    CHECK(console.execute("help dev port") == Status::Ok);
    CHECK(drained(out) == "usage: dev port [port:int 1..65535]\r\n  TCP port\r\n");
    CHECK(console.execute("help flag") == Status::Ok);
    CHECK(drained(out) == "usage: flag [n:int]\r\n  A flag\r\n");
    CHECK(console.execute("help help") == Status::Ok);
    CHECK(drained(out) == "usage: help [cmd [subcmd]]\r\n  List commands (help [cmd [subcmd]])\r\n");
    CHECK(console.execute("help history") == Status::Ok);
    CHECK(drained(out) == "usage: history [clear]\r\n  Show or clear history (history [clear])\r\n");
    CHECK(console.execute("help nope") == Status::NotFound);
    CHECK(drained(out) == "error: unknown command 'nope' (try 'help')\r\n");
    CHECK(console.execute("help net nope") == Status::NotFound);
    CHECK(drained(out) == "error: unknown command 'nope' (try 'help')\r\n");
}

TEST_CASE(console_history_builtin_shows_and_clears) {
    RecordingOutput out;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    type(console, "status\r");
    CHECK(console.history().count() == 1U);
    type(console, "ping 1\r");
    CHECK(console.history().count() == 2U);
    static_cast<void>(drained(out));
    CHECK(console.execute("history") == Status::Ok);
    CHECK(drained(out) == "  1  status\r\n  2  ping 1\r\n");
    CHECK(console.execute("history clear") == Status::Ok);
    CHECK((drained(out) == "history cleared\r\n") && (console.history().count() == 0U));
    CHECK(console.execute("history") == Status::Ok);
    CHECK(drained(out).empty());  // an empty history prints nothing
    CHECK(console.execute("history now") == Status::InvalidArgs);
    CHECK(drained(out) == "error: unknown argument 'now'\r\n");
    CHECK(console.execute("history clear now") == Status::InvalidArgs);
    static_cast<void>(drained(out));
}

TEST_CASE(console_reports_dispatch_errors) {
    RecordingOutput out;
    Device device;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.add(kNetGroup));
    CHECK(console.add(kDev, device));
    CHECK(console.execute("nope") == Status::NotFound);
    CHECK(drained(out) == "error: unknown command 'nope' (try 'help')\r\n");
    CHECK(console.execute("") == Status::Ok);
    CHECK(drained(out).empty());
    CHECK(console.execute("net") == Status::InvalidArgs);
    CHECK(drained(out) == "error: 'net' needs a subcommand:\r\n  ip  Set ip\r\n");
    CHECK(console.execute("dev") == Status::InvalidArgs);  // a group inside a transparent table
    CHECK(drained(out) == "error: 'dev' needs a subcommand:\r\n  port  TCP port\r\n  rpm   Set rpm\r\n");
    CHECK(console.execute("net ip") == Status::InvalidArgs);
    CHECK(drained(out) == "error: missing argument 1 <addr:ipv4>\r\n");
    CHECK(console.execute(R"(net ip "1.2.3)") == Status::InvalidArgs);
    CHECK(drained(out) == "error: unterminated quote\r\n");
    CHECK(console.execute("status extra") == Status::InvalidArgs);
    CHECK(drained(out) == "error: unexpected argument 1 'extra'\r\n");
    CHECK(console.execute("ping 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18") == Status::InvalidArgs);
    CHECK(drained(out) == "error: too many words\r\n");
    std::string longLine{"\""};
    longLine.append(200U, 'a');
    longLine += R"(\a")";
    CHECK(console.execute(longLine) == Status::InvalidArgs);
    CHECK(drained(out) == "error: line too long\r\n");
    CHECK(console.execute(R"(ping "3\")") == Status::InvalidArgs);  // an unclosed quote
    CHECK(drained(out) == "error: unterminated quote\r\n");
    CHECK(console.execute(R"(ping "3\\")") == Status::InvalidArgs);  // a quoted escape the parser rejects
    CHECK(drained(out).find("is not a valid") != std::string::npos);
}

TEST_CASE(console_without_quoted_args_splits_on_whitespace_only) {
    RecordingOutput out;
    Console<MinimalConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.execute("   ") == Status::Ok);  // the plain path skips blank lines too
    CHECK(drained(out).empty());
    // Quotes are not stripped here, so the token cannot parse as an integer.
    CHECK(console.execute(R"(ping "3")") == Status::InvalidArgs);
    CHECK(drained(out).find("is not a valid") != std::string::npos);
    CHECK(console.execute("  ping\t4  ") == Status::Ok);  // a tab separates words here
    CHECK(drained(out) == "ping 4\r\n");
    CHECK(console.execute("help status") == Status::Ok);
    CHECK(drained(out) == "usage: status\r\n  Show status\r\n");
    // maxTokens caps the plain splitter as well.
    CHECK(console.execute("ping 1 2 3 4 5 6 7 8 9 10") == Status::InvalidArgs);
    static_cast<void>(drained(out));
}

TEST_CASE(console_history_off_has_no_builtin_and_no_ring) {
    RecordingOutput out;
    Console<kNoHistoryConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.execute("help") == Status::NotFound);
    CHECK(drained(out) == "error: unknown command 'help' (try 'help')\r\n");
    CHECK(console.execute("history") == Status::NotFound);
    CHECK(drained(out) == "error: unknown command 'history' (try 'help')\r\n");
    CHECK(console.add(kHelpGroup));  // help is not reserved when the built-in is off
    type(console, "ping 5\r");
    const std::string echo{drained(out)};  // the editor redraws, the console answers
    CHECK((echo.find("ping 5\r\n") != std::string::npos) && echo.ends_with("> "));
    console.feed(0x03U);  // Ctrl-C: cancelled, prompt reprinted
    CHECK(drained(out).ends_with("> "));
    type(console, "pin");
    console.feed(0x09U);  // Tab completes a top-level name with both builtins off
    CHECK(console.editor().line() == "ping ");
    static_cast<void>(drained(out));
    console.editor().clear();
    type(console, "ping 6");  // Tab in the argument position of a plain command
    console.feed(0x09U);
    CHECK(console.editor().line() == "ping 6");
    static_cast<void>(drained(out));
    QueueInput many{"ping 7\rping 8\r"};  // 14 bytes, maxBytesPerPoll is 4
    console.setInput(many);
    CHECK(console.poll() == 4U);
    CHECK(console.poll() == 4U);
    CHECK(console.poll() == 4U);
    CHECK(console.poll() == 2U);
    CHECK(console.poll() == 0U);
    static_cast<void>(drained(out));
}

TEST_CASE(console_tab_completion_completes_builtins_and_arguments) {
    RecordingOutput out;
    Device device;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.add(kNetGroup));
    CHECK(console.add(kDev, device));
    const auto completes = [&](std::string_view before, std::string_view after) noexcept {
        console.editor().clear();
        static_cast<void>(drained(out));
        type(console, before);
        console.feed(0x09U);
        CHECK(console.editor().line() == after);
        static_cast<void>(drained(out));
    };
    completes("pi", "ping ");     // a child of a transparent table
    completes("ne", "net ");      // a direct group entry
    completes("hi", "history ");  // the history built-in
    completes("help st", "help status ");
    completes("history c", "history clear ");
    completes("dev por", "dev port ");    // an entry name inside a group
    completes("net i", "net ip ");        // a direct group's child
    completes("dev port ", "dev port ");  // Tab in a bound argument position
    console.editor().clear();
    static_cast<void>(drained(out));
    type(console, "zz ");
    console.feed(0x09U);  // an unknown completed word stops the walk before any child lookup
    CHECK(console.editor().line() == "zz ");
    CHECK(drained(out).find("status") == std::string::npos);  // proof: no top-level listing either
    console.editor().clear();
    static_cast<void>(drained(out));
    console.feed(0x09U);  // Tab on an empty line lists the top level
    const std::string listing{drained(out)};
    CHECK(listing.find("status") != std::string::npos);
    CHECK(listing.find("net") != std::string::npos);
    CHECK(listing.find("help") != std::string::npos);
}

TEST_CASE(console_enumerate_follows_help_and_history_depth) {
    std::array<detail::ConsoleEntry, 2U> entries{{
        {&kPlain, &detail::consoleNodeOf<decltype(kPlain)>, nullptr},
        {&kNetGroup, &detail::consoleNodeOf<decltype(kNetGroup)>, nullptr},
    }};
    const std::span<const detail::ConsoleEntry> top{entries};
    const auto candidates = [&](std::array<std::string_view, 4U> done, std::size_t wordCount,
                                std::string_view prefix) noexcept {
        CandidateSink sink{};
        detail::consoleEnumerate(top, std::span<const std::string_view>{done}.first(wordCount), prefix,
                                 CompletionSink{sink}, FullConfig);
        return sink.text;
    };
    // `history`: only a bare `history ` completes, and only to `clear`.
    CHECK(candidates({"history"}, 1U, "") == "clear,");
    CHECK(candidates({"history", "clear"}, 2U, "") == "");
    // `help ` lists the top level; `help <prefix> ` filters it.
    const std::string tops{candidates({"help"}, 1U, "")};
    CHECK((tops.find("status,") != std::string::npos) && (tops.find("ping,") != std::string::npos) &&
          (tops.find("net,") != std::string::npos) && (tops.find("help,") != std::string::npos) &&
          (tops.find("history,") != std::string::npos));
    CHECK(candidates({"help"}, 1U, "hi") == "history,");
    // `help <cmd> ` lists that command's children; leaves and unknown words take none.
    CHECK(candidates({"help", "net"}, 2U, "") == "ip,");
    CHECK(candidates({"help", "net"}, 2U, "i") == "ip,");
    CHECK(candidates({"help", "net"}, 2U, "z") == "");
    CHECK(candidates({"help", "status"}, 2U, "") == "");
    CHECK(candidates({"help", "unknown"}, 2U, "") == "");
    // Deeper paths: descend through groups, stop at the first leaf or unknown word.
    CHECK(candidates({"help", "net", "ip"}, 3U, "") == "");
    CHECK(candidates({"help", "net", "zz"}, 3U, "") == "");
    CHECK(candidates({"help", "net", "ip", "x"}, 4U, "") == "");
}

TEST_CASE(console_plain_splitter_rejects_overflowing_word_counts) {
    RecordingOutput out;
    Console<MinimalConfig> console;  // maxTokens == 8, enableQuotedArgs == false
    console.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(console.execute("ping 1 2 3 4 5 6 7 8") == Status::InvalidArgs);  // 9 words: fail closed
    CHECK(drained(out) == "error: too many words\r\n");
    CHECK(console.execute("ping 1 2 3 4 5 6 7") == Status::InvalidArgs);  // exactly 8 words: dispatched
    CHECK(drained(out).find("unexpected argument") != std::string::npos);
    CHECK(console.execute("ping 1 2 3 4 5 6 7 ") == Status::InvalidArgs);  // 8 words + trailing space: dispatched
    CHECK(drained(out).find("too many words") == std::string::npos);
}

TEST_CASE(console_plain_path_gives_history_its_scratch) {
    RecordingOutput out;
    Console<kPlainHistoryConfig> console;  // enableLineEditing == false, enableHistory == true
    console.feed('\r');  // submit before any output is attached: covers the null-sink branch in feed()
    console.setOutput(out);
    CHECK(console.add(kPlain));  // 1 table + the help & history built-ins fill maxCommands == 3
    type(console, "status\r");
    type(console, "ping 1\r");
    static_cast<void>(drained(out));
    CHECK(console.history().count() == 2U);  // Submit pushed history even with enableLineEditing == false
    CHECK(console.execute("history") == Status::Ok);
    CHECK(drained(out) == "  1  status\r\n  2  ping 1\r\n");  // kills Console.h:190 scratch -> {}
    CHECK(console.execute("history clear") == Status::Ok);
    CHECK(drained(out) == "history cleared\r\n");
    CHECK(console.history().count() == 0U);
    CHECK(console.execute("history") == Status::Ok);
    CHECK(drained(out).empty());
}

TEST_CASE(console_quoted_scratch_accounts_for_escaped_bytes) {
    RecordingOutput out;
    std::array<detail::ConsoleEntry, 1U> entries{{
        {&kPair, &detail::consoleNodeOf<decltype(kPair)>, nullptr},
    }};
    std::array<Token, 4U> tokens{};
    std::array<std::string_view, 4U> words{};
    std::array<char, 16U> scratch{};  // a"bcdefg (8 B) + 1\234567 (8 B) fit exactly, nothing else does
    CHECK(detail::consoleExecuteQuoted(entries, R"(p "a\"bcdefg" "1\\234567")", tokens, words, scratch,
                                       detail::HistoryAccess{}, FullConfig, &out) == Status::Ok);
    CHECK(drained(out) == "p a\"bcdefg 1\\234567\r\n");

    // The same command instantiation also answers through a real Console, so its
    // NodeOps arity trampolines are covered: the usage line walks every argument.
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPair));
    CHECK(console.execute("help p") == Status::Ok);
    CHECK(drained(out) == "usage: p <a:str> <b:str>\r\n  P\r\n");
}

TEST_CASE(console_line_editor_recall_and_draft) {
    RecordingOutput out;
    Console<FullConfig> console;
    console.setOutput(out);
    CHECK(console.add(kPlain));
    type(console, "status\r");
    type(console, "ping 2\r");
    static_cast<void>(drained(out));
    type(console, "ab");
    type(console, "\x1b[A");  // Up: newest entry
    CHECK(console.editor().line() == "ping 2");
    type(console, "\x1b[A");  // Up: older entry
    CHECK(console.editor().line() == "status");
    type(console, "\x1b[B");  // Down: back toward the newest
    CHECK(console.editor().line() == "ping 2");
    type(console, "\x1b[B");  // Down past the newest: the draft returns
    CHECK(console.editor().line() == "ab");
    type(console, "\x03");  // Ctrl-C
    CHECK(console.editor().line().empty());
    CHECK(drained(out).find("^C") != std::string::npos);
}

TEST_CASE(console_poll_is_bounded_by_maxBytesPerPoll) {
    RecordingOutput out;
    Console<FullConfig> console;
    Console<MinimalConfig> minimal;
    console.setOutput(out);
    minimal.setOutput(out);
    CHECK(console.add(kPlain));
    CHECK(minimal.add(kPlain));
    QueueInput many{"status\rstatus\rstatus\rstatus\rstatus\r"};  // 35 bytes < the 64-byte cap
    console.attach(many, out);
    CHECK(console.poll() == 35U);
    CHECK(console.poll() == 0U);
    std::string lots;
    for (std::size_t i{0U}; i < 20U; ++i) {
        lots += "status\r";
    }
    QueueInput overflow{lots};
    console.setInput(overflow);
    CHECK(console.poll() == 64U);  // stops at FullConfig.maxBytesPerPoll
    CHECK(console.poll() == 64U);
    CHECK(console.poll() == 12U);  // the tail of the stream
    CHECK(console.poll() == 0U);
    QueueInput more{lots};
    minimal.attach(more, out);  // MinimalConfig caps at 64 bytes as well
    CHECK(minimal.poll() == 64U);
    CHECK(minimal.poll() == 64U);
    CHECK(minimal.poll() == 12U);
    static_cast<void>(drained(out));
}

TEST_CASE(console_instances_do_not_share_state) {
    RecordingOutput out;
    Device device;
    Console<FullConfig> first;
    Console<FullConfig> second{"$ "};
    first.setOutput(out);
    second.setOutput(out);
    CHECK(first.add(kPlain));
    CHECK(second.add(kDev, device));
    CHECK((first.entryCount() == 1U) && (second.entryCount() == 1U));
    CHECK(first.execute("status") == Status::Ok);
    CHECK(drained(out) == "status ok\r\n");
    CHECK(second.execute("status") == Status::NotFound);
    static_cast<void>(drained(out));
    type(first, "status\r");
    CHECK(first.history().count() == 1U);
    CHECK(second.history().count() == 0U);
    static_cast<void>(drained(out));
    CHECK(second.execute("halt") == Status::Ok);
    CHECK((device.rpm == 0) && (second.prompt() == "$ "));
}

// Every public member of every instantiated config, so each instantiation carries
// its own coverage instead of borrowing it from another config.
template <ConsoleConfig Cfg>
void exerciseConsoleApi(Console<Cfg>& console, RecordingOutput& out, Device& device) noexcept {
    QueueInput input{"ab\r"};
    console.setOutput(out);
    console.setInput(input);
    console.attach(input, out);
    console.setPrompt("> ");
    static_cast<void>(console.prompt());
    console.printPrompt();
    static_cast<void>(console.add(kA));
    static_cast<void>(console.add(kDev, device));
    static_cast<void>(console.entryCount());
    static_cast<void>(console.editor());
    static_cast<void>(console.execute("nope"));
    console.feed('q');
    console.feed('\r');
    const std::array<std::uint8_t, 2U> bytes{{'z', '\r'}};
    console.feed(std::span<const std::uint8_t>{bytes});
    static_cast<void>(console.poll());
    if constexpr (Cfg.enableLineEditing) {
        console.feed(0x03U);
        console.feed(0x09U);
    }
    if constexpr (Cfg.enableHistory) {
        static_cast<void>(console.history().count());
    }
}

TEST_CASE(console_api_is_covered_for_every_instantiation) {
    RecordingOutput out;
    Device device;
    Console<FullConfig> full;
    Console<MinimalConfig> minimal;
    Console<kNoHistoryConfig> noHistory;
    exerciseConsoleApi(full, out, device);
    exerciseConsoleApi(minimal, out, device);
    exerciseConsoleApi(noHistory, out, device);
    CHECK(!out.text().empty());
}
