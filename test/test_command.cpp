#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "ConsoleCore/Command.h"
#include "test_harness.h"

using namespace ConsoleCore;

namespace {

enum class LogLevel : std::uint8_t { Debug, Info, Warn };

struct Settings {
    std::uint16_t port{8080U};
    LogLevel level{LogLevel::Info};
    bool dhcp{true};
    float ratio{0.5F};
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
    char host[8]{"node"};
    IPv4Addr ip{{10U, 0U, 0U, 1U}};
    MacAddress mac{};
    FixedBytes<4U> key{};
};

Settings gSettings{};
std::uint32_t gChanges{0U};
std::int32_t gLast{0};

class Motor {
public:
    Status setRpm(OutputWriter& out, std::int32_t rpm) noexcept {
        rpm_ = rpm;
        out.println("rpm = ", rpm);
        return Status::Ok;
    }
    void stop() noexcept { rpm_ = 0; }
    [[nodiscard]] Status check(std::int32_t maxRpm) const noexcept {
        return (rpm_ <= maxRpm) ? Status::Ok : Status::Error;
    }
    void show(OutputWriter& out) const noexcept { out.println("rpm is ", rpm_); }

    std::int32_t rpm_{0};
    std::uint16_t limit{100U};
};

struct Padding {
    std::array<std::uint32_t, 4U> words{1U, 2U, 3U, 4U};
};

// Motor is not the first base: dispatch must adjust the pointer before erasing it.
struct DerivedMotor final : Padding, Motor {};

// Handlers may be virtual: the member pointer dispatches through the vtable.
class Pump {
public:
    Pump() noexcept = default;
    Pump(const Pump&) = delete;
    Pump& operator=(const Pump&) = delete;
    Pump(Pump&&) = delete;
    Pump& operator=(Pump&&) = delete;
    virtual ~Pump() noexcept = default;
    virtual void prime() noexcept { gLast = 1; }
    virtual Status flow(OutputWriter& out, std::int32_t rate) noexcept {
        out.println("flow ", rate);
        return Status::Ok;
    }
};

class FastPump final : public Pump {
public:
    void prime() noexcept override { gLast = 2; }
};

void record(std::int32_t value) noexcept { gLast = value; }

Status sum(OutputWriter& out, std::int32_t a, std::optional<std::int32_t> b) noexcept {
    out.println("sum = ", a + b.value_or(0));
    return Status::Ok;
}

void onPort(std::uint16_t /*port*/) noexcept { ++gChanges; }

// A Custom<std::string_view> whose parse() has no maxLen(); bound to a char[5] field
// it must still reject a token that does not fit (review #781).
std::optional<std::string_view> parseTag(std::string_view text) noexcept {
    if (text.empty() || (text.front() == '!')) {
        return std::nullopt;
    }
    return text;
}
// Non-null validate(): reject a leading '@', so CustomArg::accepts' non-null side runs.
bool validateTag(const std::string_view& value) noexcept { return !value.empty() && (value.front() != '@'); }
// Non-null completer(): covers CustomArg::enumerateCompletions' complete_ != nullptr side.
void tagChoices(std::string_view prefix, CompletionSink emit) noexcept {
    detail::emitIfPrefix("abcd", prefix, true, emit);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
char gTagField[5]{"init"};
// NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
char gTag2Field[5]{"init"};
std::uint32_t gTagChanges{0U};
std::size_t gTagLen{0U};
std::array<char, 8> gTagSeen{};

void onTag(std::string_view value) noexcept {
    ++gTagChanges;
    gTagLen = value.size();
    for (std::size_t i{0U}; i < value.size(); ++i) {
        gTagSeen[i] = value[i];
    }
}

class Candidates {
public:
    void operator()(std::string_view candidate) const noexcept {
        out_.write(candidate);
        out_.write(",");
    }
    [[nodiscard]] std::string_view text() const noexcept { return out_.text(); }

private:
    mutable harness::RecordingOutput out_;
};

}  // namespace

template <>
struct ConsoleCore::EnumTraits<LogLevel> {
    static constexpr auto entries =
        makeEnumMap<LogLevel>({{LogLevel::Debug, "debug"}, {LogLevel::Info, "info"}, {LogLevel::Warn, "warn"}});
};

namespace {

constexpr auto kNet =
    Group("net", "Network settings",
          Cmd("sum", "Add numbers", Args(Int<std::int32_t>("a"), Opt(Int<std::int32_t>("b"))), &sum),
          Cmd("ip", "Set address", Args(IPv4("addr"), Opt(IPv4("mask")).defaulted(IPv4Addr{{255U, 255U, 255U, 0U}})),
              [](OutputWriter& out, IPv4Addr addr, IPv4Addr mask) { out.println(addr, ' ', mask); }),
          Cmd("echo", "Echo words", Args(Variadic("words").minCount(1).maxCount(2)),
              [](OutputWriter& out, std::span<const std::string_view> words) -> Status {
                  for (const std::string_view word : words) {
                      out.print('[', word, ']');
                  }
                  out.newline();
                  return words.size() == 2U ? Status::Error : Status::Ok;
              }),
          Cmd("rec", "Record a value", Args(Int<std::int32_t>("v")), &record),
          Cmd("say", "Say text", Args(Str("text").len(1, 16)),
              [](OutputWriter& out, std::string_view text) { out.println(text); }),
          // Two escaped quoted tokens (and an unescaped one in between) of 2..3 words.
          Cmd("pair", "Quote pair", Args(Variadic("words").minCount(2).maxCount(3)),
              [](OutputWriter& out, std::span<const std::string_view> words) {
                  for (const std::string_view word : words) {
                      out.print('[', word, ']');
                  }
                  out.newline();
              }));

constexpr auto kCfg =
    Group("cfg", "Configuration", Bind("port", "TCP port", &gSettings.port, Int<std::uint16_t>("port").range(1, 65535)),
          Bind("level", "Log level", &gSettings.level, Enum<LogLevel>("level")),
          Bind("dhcp", "DHCP client", &gSettings.dhcp, Bool("on")).readOnly(),
          Bind("ratio", "Ratio", &gSettings.ratio, Float<float>("r").range(0.0F, 1.0F)),
          Bind("host", "Hostname", &gSettings.host, Str("host").len(1, 7).charset(Charset::Hostname)),
          Bind("ip", "Address", &gSettings.ip, IPv4("ip")), Bind("mac", "MAC", &gSettings.mac, MacAddr("mac")),
          Bind("key", "Key", &gSettings.key, HexBytes<4U>("key")),
          Bind("watched", "Watched port", &gSettings.port, Int<std::uint16_t>("port")).onChange(&onPort));

constexpr auto kCli = CommandSet(kNet, kCfg, Cmd("ping", "Reply pong", Args(), [] { gLast = -1; }),
                                 Cmd("one", "Status only", Args(Int<std::int32_t>("v")),
                                     [](std::int32_t v) { return v > 0 ? Status::Ok : Status::Error; }));

constexpr auto kMotorCli = CommandSet(Group(
    "motor", "Motor", Cmd("rpm", "Set RPM", Args(Int<std::int32_t>("rpm").range(-6000, 6000).step(50)), &Motor::setRpm),
    Cmd("stop", "Stop", Args(), &Motor::stop), Cmd("check", "Check", Args(Int<std::int32_t>("limit")), &Motor::check),
    Cmd("show", "Show", Args(), &Motor::show), Bind("limit", "Limit", &Motor::limit, Int<std::uint16_t>("limit"))));

constexpr auto kPumpCli = CommandSet(Cmd("prime", "Prime", Args(), &Pump::prime),
                                     Cmd("flow", "Flow", Args(Int<std::int32_t>("rate")), &Pump::flow));

constexpr auto kGoCli = CommandSet(
    Cmd("go", "Optional then variadic",
        Args(Int<std::int32_t>("a"), Opt(Int<std::int32_t>("b")), Variadic("rest").minCount(0).maxCount(2)),
        [](OutputWriter& out, std::int32_t a, std::optional<std::int32_t> b, std::span<const std::string_view> rest) {
            out.println(a, ' ', b.value_or(-1), ' ', rest.size());
        }));

// A Custom<std::string_view> bound to a char[5] field: Bind() cannot check its length
// at compile time (no maxLen()), so the runtime textFits() guard decides (review #781).
constexpr auto kTagCli = CommandSet(
    Group("box", "Box",
          // no validate(), no completer(): the validate_ == nullptr / complete_ == nullptr sides.
          Bind("tag", "Tag", &gTagField, Custom<std::string_view>("tag", &parseTag, nullptr, "tag")).onChange(&onTag),
          // validate() + completer(): the non-null sides, same char[5]/onChange instantiation.
          Bind("tag2", "Tag2", &gTag2Field,
               Custom<std::string_view>("tag2", &parseTag, &validateTag, "tag").completer(&tagChoices))
              .onChange(&onTag)));

struct Fixture {
    harness::RecordingOutput sink;
    OutputWriter out{sink, false};

    template <typename Table>
    Status run(const Table& table, std::string_view line) noexcept {
        sink.clear();
        return table.dispatch(line, out);
    }
};

using Path = std::initializer_list<std::string_view>;

// Runs every leaf's help, completion at each argument position and the arity
// check, so every type-erased thunk of every command type in a table executes.
template <typename Table>
void exerciseEveryLeaf(const Table& table, std::initializer_list<Path> paths) {
    harness::RecordingOutput sink;
    OutputWriter out{sink, false};
    Candidates candidates;
    for (const Path& path : paths) {
        std::string help{"help"};
        std::array<std::string_view, 8U> words{};
        std::size_t count{0U};
        for (const std::string_view word : path) {
            help.append(" ").append(word);
            words.at(count) = word;
            ++count;
        }
        sink.clear();
        CHECK(table.dispatch(help, out) == Status::Ok);
        CHECK(sink.text().starts_with("usage: "));
        CHECK(table.dispatch(help.substr(5U) + " x x x x x x", out) != Status::Ok);
        for (std::size_t extra{0U}; extra < 4U; ++extra) {
            table.enumerateCompletions(std::span<const std::string_view>{words}.first(count + extra), "",
                                       CompletionSink{candidates});
            words.at(count + extra) = "x";
        }
    }
}

}  // namespace

TEST_CASE(every_leaf_has_help_completion_and_arity) {
    exerciseEveryLeaf(kCli, {{"net", "sum"},
                             {"net", "ip"},
                             {"net", "echo"},
                             {"net", "rec"},
                             {"net", "say"},
                             {"net", "pair"},
                             {"cfg", "port"},
                             {"cfg", "level"},
                             {"cfg", "dhcp"},
                             {"cfg", "ratio"},
                             {"cfg", "host"},
                             {"cfg", "ip"},
                             {"cfg", "mac"},
                             {"cfg", "key"},
                             {"cfg", "watched"},
                             {"ping"},
                             {"one"}});
    exerciseEveryLeaf(kPumpCli, {{"prime"}, {"flow"}});
    exerciseEveryLeaf(kGoCli, {{"go"}});
    exerciseEveryLeaf(kMotorCli,
                      {{"motor", "rpm"}, {"motor", "stop"}, {"motor", "check"}, {"motor", "show"}, {"motor", "limit"}});
}

TEST_CASE(command_dispatch_typed_handlers) {
    Fixture f;
    CHECK(f.run(kCli, "net sum 2 40") == Status::Ok);
    CHECK(f.sink.text() == "sum = 42\r\n");
    CHECK(f.run(kCli, "net sum 2") == Status::Ok);
    CHECK(f.sink.text() == "sum = 2\r\n");
    CHECK(f.run(kCli, "net ip 192.168.4.1") == Status::Ok);
    CHECK(f.sink.text() == "192.168.4.1 255.255.255.0\r\n");
    CHECK(f.run(kCli, "net ip 192.168.4.1 255.0.0.0") == Status::Ok);
    CHECK(f.sink.text() == "192.168.4.1 255.0.0.0\r\n");
    CHECK(f.run(kCli, "net echo a") == Status::Ok);
    CHECK(f.sink.text() == "[a]\r\n");
    CHECK(f.run(kCli, "net echo a b") == Status::Error);
    CHECK(f.run(kCli, "net rec -7") == Status::Ok);
    CHECK(gLast == -7);
    CHECK(f.run(kCli, R"(net say "a \"q\" b")") == Status::Ok);
    CHECK(f.sink.text() == "a \"q\" b\r\n");
    CHECK(f.run(kCli, "ping") == Status::Ok);
    CHECK(gLast == -1);
    CHECK(f.run(kCli, "one 1") == Status::Ok);
    CHECK(f.run(kCli, "one 0") == Status::Error);
    CHECK(f.run(kCli, "  ") == Status::Ok);
    CHECK(f.sink.text().empty());
}

TEST_CASE(dispatch_gives_every_escaped_token_its_own_scratch) {
    Fixture f;
    // Review #862: dispatchLine advances the scratch offset only for escaped tokens. Mutating
    // it to `used += 0U` makes the second escaped token overwrite the first: '[c\d][c\d]'.
    CHECK(f.run(kCli, R"(net pair "a\"b" "c\\d")") == Status::Ok);
    CHECK(f.sink.text() == "[a\"b][c\\d]\r\n");
    // An unescaped word aliases the input line, so it must consume no scratch space either.
    CHECK(f.run(kCli, R"(net pair "a\"b" plain "c\\d")") == Status::Ok);
    CHECK(f.sink.text() == "[a\"b][plain][c\\d]\r\n");
    CHECK(f.run(kCli, "net pair one") == Status::InvalidArgs);

    // Tight scratch capacity (review #889 F3): the quoted word "plain" must consume 0 bytes, so
    // 3 + 3 escaped bytes fit in exactly 6 (counting a quoted word as escaped needs 11, charging
    // text->size() + 1 needs 8). One byte less than needed must fail: 6 bytes are genuinely
    // required, and a quoted-word count of 8 overrunning a 5-byte span still reports 'Ok'.
    f.sink.clear();
    CHECK(kCli.dispatch<8U, 6U>(R"(net pair "a\"b" "plain" "c\\d")", f.out) == Status::Ok);
    CHECK(f.sink.text() == "[a\"b][plain][c\\d]\r\n");
    f.sink.clear();
    CHECK(kCli.dispatch<8U, 5U>(R"(net pair "a\"b" "plain" "c\\d")", f.out) == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: line too long\r\n");
}

TEST_CASE(command_rejects_bad_arity_and_values) {
    Fixture f;
    CHECK(f.run(kCli, "net sum") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: missing argument 1 <a:int>\r\n");
    CHECK(f.run(kCli, "net sum 1 2 3") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: unexpected argument 3 '3'\r\n");
    CHECK(f.run(kCli, "net sum 1 x") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: argument 2 'x' is not a valid [b:int]\r\n");
    CHECK(f.run(kCli, "net echo") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: missing argument 1 [words:str...]\r\n");
    CHECK(f.run(kCli, "net echo a b c") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: unexpected argument 3 'c'\r\n");
    CHECK(f.run(kCli, "ping x") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: unexpected argument 1 'x'\r\n");
    CHECK(f.run(kCli, "net say \"\"") == Status::InvalidArgs);
}

TEST_CASE(command_reports_line_and_lookup_errors) {
    Fixture f;
    CHECK(f.run(kCli, "bogus") == Status::NotFound);
    CHECK(f.sink.text() == "error: unknown command 'bogus' (try 'help')\r\n");
    CHECK(f.run(kCli, "net bogus") == Status::NotFound);
    CHECK(f.run(kCli, "net") == Status::InvalidArgs);
    CHECK(f.sink.text().starts_with("error: 'net' needs a subcommand:\r\n  sum   Add numbers\r\n"));
    CHECK(f.run(kCli, "net say \"open") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: unterminated quote\r\n");

    harness::RecordingOutput sink;
    OutputWriter out{sink, false};
    CHECK(kCli.dispatch<2U, 64U>("net sum 1 2", out) == Status::InvalidArgs);
    CHECK(sink.text() == "error: too many words\r\n");
    sink.clear();
    CHECK(kCli.dispatch<4U, 2U>(R"(net say "a\"bc")", out) == Status::InvalidArgs);
    CHECK(sink.text() == "error: line too long\r\n");
}

TEST_CASE(command_help_is_aligned) {
    Fixture f;
    CHECK(f.run(kCli, "help") == Status::Ok);
    CHECK(f.sink.text() ==
          "  net   Network settings\r\n  cfg   Configuration\r\n  ping  Reply pong\r\n  one   Status only\r\n");
    CHECK(f.run(kCli, "help ping") == Status::Ok);
    CHECK(f.sink.text() == "usage: ping\r\n  Reply pong\r\n");
    CHECK(f.run(kCli, "help net ip") == Status::Ok);
    CHECK(f.sink.text() == "usage: net ip <addr:ipv4> [mask:ipv4]\r\n  Set address\r\n");
    CHECK(f.run(kCli, "help net echo") == Status::Ok);
    CHECK(f.sink.text() == "usage: net echo [words:str...]\r\n  Echo words\r\n");
    CHECK(f.run(kCli, "help cfg dhcp") == Status::Ok);
    CHECK(f.sink.text() == "usage: cfg dhcp\r\n  DHCP client\r\n");
    CHECK(f.run(kCli, "help cfg") == Status::Ok);
    CHECK(f.sink.text().starts_with("cfg - Configuration\r\n  port     TCP port\r\n"));
    CHECK(f.run(kCli, "help nope") == Status::NotFound);
}

TEST_CASE(bind_gets_and_validated_sets) {
    Fixture f;
    CHECK(f.run(kCli, "cfg port") == Status::Ok);
    CHECK(f.sink.text() == "port = 8080\r\n");
    CHECK(f.run(kCli, "cfg port 443") == Status::Ok);
    CHECK(f.sink.text() == "port = 443\r\n");
    CHECK(f.run(kCli, "cfg port 0") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: argument 1 '0' is not a valid [port:int 1..65535]\r\n");
    CHECK(gSettings.port == 443U);
    CHECK(f.run(kCli, "cfg port 1 2") == Status::InvalidArgs);

    CHECK(f.run(kCli, "cfg level WARN") == Status::Ok);
    CHECK(f.sink.text() == "level = warn\r\n");
    CHECK(f.run(kCli, "cfg level loud") == Status::InvalidArgs);
    gSettings.level = static_cast<LogLevel>(7U);  // unmapped values print as empty text
    CHECK(f.run(kCli, "cfg level") == Status::Ok);
    CHECK(f.sink.text() == "level = \r\n");
    CHECK(f.run(kCli, "cfg dhcp") == Status::Ok);
    CHECK(f.sink.text() == "dhcp = true\r\n");
    CHECK(f.run(kCli, "cfg dhcp off") == Status::ReadOnly);
    CHECK(f.sink.text() == "error: 'dhcp' is read-only\r\n");
    CHECK(f.run(kCli, "cfg ratio 0.25") == Status::Ok);
    CHECK(f.sink.text() == "ratio = 0.250\r\n");
    CHECK(f.run(kCli, "cfg host esp-1") == Status::Ok);
    CHECK(f.sink.text() == "host = esp-1\r\n");
    CHECK(f.run(kCli, "cfg host esp-1234") == Status::InvalidArgs);
    CHECK(f.run(kCli, "cfg ip 1.2.3.4") == Status::Ok);
    CHECK(f.sink.text() == "ip = 1.2.3.4\r\n");
    CHECK(f.run(kCli, "cfg mac 01:02:03:04:05:06") == Status::Ok);
    CHECK(f.sink.text() == "mac = 01:02:03:04:05:06\r\n");
    CHECK(f.run(kCli, "cfg key 0xA0B1") == Status::Ok);
    CHECK(f.sink.text() == "key = A0B1\r\n");

    const std::uint32_t before = gChanges;
    CHECK(f.run(kCli, "cfg watched 99") == Status::Ok);
    CHECK(gChanges == before + 1U);
    CHECK(f.run(kCli, "cfg watched") == Status::Ok);
    CHECK(gChanges == before + 1U);
}

TEST_CASE(bind_custom_string_view_guards_char_field_capacity) {
    Fixture f;
    gTagChanges = 0U;

    // parse() returns std::nullopt: rejected before commit, field untouched, no callback.
    CHECK(f.run(kTagCli, "box tag !x") == Status::InvalidArgs);
    CHECK(std::string_view(gTagField) == "init");
    CHECK(gTagChanges == 0U);

    // parse() returns a token of exactly the array size (5): no room for the NUL -> rejected.
    CHECK(f.run(kTagCli, "box tag abcde") == Status::InvalidArgs);
    CHECK(std::string_view(gTagField) == "init");
    CHECK(gTagChanges == 0U);

    // parse() returns 4 chars: fits, stored NUL-terminated, callback sees the exact value.
    CHECK(f.run(kTagCli, "box tag abcd") == Status::Ok);
    CHECK(std::string_view(gTagField) == "abcd");
    CHECK(gTagChanges == 1U);
    CHECK(gTagLen == 4U);
    CHECK(std::string_view(gTagSeen.data(), gTagLen) == "abcd");

    // tag2 carries a validate(): an accepted value commits, a validate-rejected one does not.
    CHECK(f.run(kTagCli, "box tag2 wxyz") == Status::Ok);
    CHECK(std::string_view(gTag2Field) == "wxyz");
    CHECK(f.run(kTagCli, "box tag2 @bad") == Status::InvalidArgs);
    CHECK(std::string_view(gTag2Field) == "wxyz");

    // Tab completion drives the Custom<std::string_view> arg-completion thunks for both a
    // plain (tag: no candidates) and a completer-bearing (tag2) validator.
    const std::array<std::string_view, 2> plainWords{"box", "tag"};
    Candidates plain;
    kTagCli.enumerateCompletions(plainWords, "", CompletionSink{plain});
    CHECK(plain.text().empty());
    const std::array<std::string_view, 2> choiceWords{"box", "tag2"};
    Candidates withChoices;
    kTagCli.enumerateCompletions(choiceWords, "", CompletionSink{withChoices});
    CHECK(withChoices.text() == "abcd,");
}

TEST_CASE(member_handlers_and_bindings_use_the_context) {
    Fixture f;
    Motor motor;
    f.sink.clear();
    CHECK(kMotorCli.dispatch("motor rpm 1500", f.out, motor) == Status::Ok);
    CHECK(motor.rpm_ == 1500);
    CHECK(f.sink.text() == "rpm = 1500\r\n");
    CHECK(kMotorCli.dispatch("motor rpm 1510", f.out, motor) == Status::InvalidArgs);
    CHECK(kMotorCli.dispatch("motor check 1000", f.out, motor) == Status::Error);
    CHECK(kMotorCli.dispatch("motor check 2000", f.out, motor) == Status::Ok);
    CHECK(kMotorCli.dispatch("motor stop", f.out, motor) == Status::Ok);
    CHECK(motor.rpm_ == 0);
    f.sink.clear();
    CHECK(kMotorCli.dispatch("motor show", f.out, motor) == Status::Ok);
    CHECK(f.sink.text() == "rpm is 0\r\n");
    CHECK(kMotorCli.dispatch("motor limit 300", f.out, motor) == Status::Ok);
    CHECK(motor.limit == 300U);

    CHECK(f.run(kMotorCli, "motor stop") == Status::Error);
    CHECK(f.sink.text() == "error: 'stop' has no bound context\r\n");
    CHECK(f.run(kMotorCli, "motor limit") == Status::Error);
}

TEST_CASE(optional_before_variadic_may_be_omitted) {
    Fixture f;
    CHECK(f.run(kGoCli, "go 5") == Status::Ok);
    CHECK(f.sink.text() == "5 -1 0\r\n");
    CHECK(f.run(kGoCli, "go 5 6") == Status::Ok);
    CHECK(f.sink.text() == "5 6 0\r\n");
    CHECK(f.run(kGoCli, "go 5 6 x y") == Status::Ok);
    CHECK(f.sink.text() == "5 6 2\r\n");
    CHECK(f.run(kGoCli, "go 5 6 x y z") == Status::InvalidArgs);
    CHECK(f.sink.text() == "error: unexpected argument 5 'z'\r\n");
}

TEST_CASE(context_of_a_derived_class_is_adjusted_to_the_handler_class) {
    Fixture f;
    DerivedMotor derived;
    CHECK(kMotorCli.dispatch("motor rpm 1500", f.out, derived) == Status::Ok);
    CHECK(kMotorCli.dispatch("motor limit 300", f.out, derived) == Status::Ok);
    CHECK(derived.rpm_ == 1500);
    CHECK(derived.limit == 300U);
    CHECK(derived.words == std::array<std::uint32_t, 4U>{1U, 2U, 3U, 4U});
}

TEST_CASE(member_handlers_may_be_virtual) {
    Fixture f;
    FastPump pump;  // converted to Pump& by dispatch
    CHECK(kPumpCli.dispatch("prime", f.out, pump) == Status::Ok);
    CHECK(gLast == 2);
    CHECK(kPumpCli.dispatch("flow 7", f.out, pump) == Status::Ok);
    CHECK(f.sink.text() == "flow 7\r\n");
}

TEST_CASE(cmd_runs_capturing_lambdas) {
    std::int32_t total = 0;
    const auto add = Cmd("add", "Add", Args(Int<std::int32_t>("v")), [&total](std::int32_t v) { total += v; });
    const std::array<std::string_view, 1U> words{"5"};
    harness::RecordingOutput sink;
    OutputWriter out{sink, false};
    CHECK(add.run(words, out) == Status::Ok);
    CHECK(add.run(words, out) == Status::Ok);
    CHECK(total == 10);
    CHECK(add.run({}, out) == Status::InvalidArgs);
    CHECK(add.name() == "add");
}

TEST_CASE(completion_walks_commands_and_arguments) {
    const auto complete = [](std::initializer_list<std::string_view> list, std::string_view prefix, Candidates& sink) {
        const std::span<const std::string_view> words{list.begin(), list.size()};
        kCli.enumerateCompletions(words, prefix, CompletionSink{sink});
        return sink.text();
    };
    Candidates root;
    CHECK(complete({}, "", root) == "help,net,cfg,ping,one,");
    Candidates sub;
    CHECK(complete({"net"}, "e", sub) == "echo,");
    Candidates help;
    CHECK(complete({"help"}, "c", help) == "cfg,");
    Candidates helpLeaf;
    CHECK(complete({"help", "ping"}, "", helpLeaf).empty());
    Candidates unknown;
    CHECK(complete({"zzz"}, "", unknown).empty());
    Candidates enumArg;
    CHECK(complete({"cfg", "level"}, "W", enumArg) == "warn,");
    Candidates readOnly;
    CHECK(complete({"cfg", "dhcp"}, "", readOnly).empty());
    Candidates variadic;
    CHECK(complete({"net", "echo", "a", "b"}, "", variadic).empty());
    Candidates pastEnd;
    CHECK(complete({"cfg", "level", "warn"}, "", pastEnd).empty());
    Candidates noArgs;
    CHECK(complete({"ping"}, "", noArgs).empty());
}
