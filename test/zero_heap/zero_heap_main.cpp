// Zero-heap proof binary: exercises every Slice 1 + Slice 2 module and is linked with
// -Wl,--wrap=malloc,calloc,realloc,free plus a poisoned operator new archive
// (scripts/ci/native_gcc_zero_heap.sh). It links only if no object here or in
// the library references a heap entry point; it then runs and checks results.
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string_view>

#include "ConsoleCore.h"

namespace {

enum class Mode : std::uint8_t { Off, Auto, On };

class BufferOutput final : public ConsoleCore::IOutput {
public:
    void write(std::string_view data) noexcept override {
        for (const char c : data) {
            if (length_ < buffer_.size()) {
                std::span<char>{buffer_}[length_] = c;
                ++length_;
            }
        }
    }
    [[nodiscard]] std::string_view text() const noexcept { return std::string_view{buffer_.data(), length_}; }

private:
    std::array<char, 256U> buffer_{};
    std::size_t length_{0U};
};

int square(int value) noexcept { return value * value; }

struct Device {
    std::uint16_t port{8080U};
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
    char host[16]{"node"};
    std::int32_t rpm{0};

    void setRpm(std::int32_t value) noexcept { rpm = value; }
};

}  // namespace

template <>
struct ConsoleCore::EnumTraits<Mode> {
    static constexpr auto entries = makeEnumMap<Mode>({{Mode::Off, "off"}, {Mode::Auto, "auto"}, {Mode::On, "on"}});
};

namespace {

using namespace ConsoleCore;

constexpr auto kCli = CommandSet(
    Group("net", "Network",
          Cmd("ip", "Set address", Args(IPv4("addr"), Opt(Int<std::uint8_t>("prefix").range(1, 32)).defaulted(24)),
              [](OutputWriter& out, IPv4Addr addr, std::uint8_t prefix) { out.print(addr, '/', prefix, ' '); }),
          Cmd("tx", "Send", Args(HexBytes<8U>("data").len(1, 8), Variadic("tags").maxCount(2)),
              [](OutputWriter& out, const FixedBytes<8U>& data, std::span<const std::string_view> tags) -> Status {
                  out.writeHexBytes(data.span());
                  out.print(' ', tags.size(), ' ');
                  return Status::Ok;
              })),
    Group("dev", "Device", Bind("port", "TCP port", &Device::port, Int<std::uint16_t>("port").range(1, 65535)),
          Bind("host", "Hostname", &Device::host, Str("host").len(1, 15).charset(Charset::Hostname)),
          Cmd("rpm", "Set RPM", Args(Int<std::int32_t>("rpm").range(-6000, 6000).step(50)), &Device::setRpm)),
    Cmd("mode", "Mode", Args(Enum<Mode>("mode"), Bool("on").strict()), [](Mode, bool) {}));

// Stateless entries for the console: one command and one plain table.
constexpr auto kConsoleCmd = Cmd("ready", "Ready", Args(), []() {});
constexpr auto kPlainCli =
    CommandSet(Cmd("status", "Status", Args(), [](OutputWriter& out) { out.println("status ok"); }));

}  // namespace

int main() {
    using namespace ConsoleCore;
    int failures = 0;
    const auto expect = [&failures](bool ok) noexcept { failures += ok ? 0 : 1; };

    int offset = 2;
    const StaticCallback<int(int), FullConfig.callbackInlineBytes> add{[offset](int v) noexcept { return v + offset; }};
    const auto bound = StaticCallback<int(int), MinimalConfig.callbackInlineBytes>::bind<&square>();
    const FunctionRef<int(int)> ref{add};
    expect(add(1) == 3);
    expect(bound(4) == 16);
    expect(ref(5) == 7);

    CommandLine<FullConfig.maxTokens> cmd;
    expect(cmd.tokenize(R"(net set "my \"ssid\"" 192.168.4.1 AA:BB:CC:DD:EE:FF 0x7f 2.5 on auto 0102)") ==
           TokenizeError::Ok);
    std::array<char, FullConfig.maxLineLength> scratch{};
    const auto ssid = unescapeToken(cmd.tokens()[2], scratch);
    expect(ssid.has_value() && (*ssid == R"(my "ssid")"));
    const auto ip = parseIPv4(cmd.token(3U));
    const auto mac = parseMac(cmd.token(4U));
    const auto hex = parseInt<std::uint8_t>(cmd.token(5U));
    const auto ratio = parseFloat<float>(cmd.token(6U));
    const auto enabled = parseBool(cmd.token(7U));
    const auto mode = parseEnum<Mode>(cmd.token(8U));
    const auto bytes = parseHexBytes<4U>(cmd.token(9U));
    expect(ip.has_value() && mac.has_value() && hex.has_value() && ratio.has_value() && enabled.has_value() &&
           mode.has_value() && bytes.has_value());

    BufferOutput sink;
    OutputWriter out{sink, false};
    if (ip.has_value() && mac.has_value() && hex.has_value() && ratio.has_value() && bytes.has_value() &&
        mode.has_value()) {
        out.print(*ip, ' ', *mac, ' ', Hex{*hex, 2U}, ' ', *ratio, ' ', enabled.value_or(false), ' ',
                  enumToString(*mode), ' ', -12, ' ', 34U, ' ');
        out.writeHexBytes(bytes->span());
        out.putChar(' ');
        writeEnumOptions<Mode>(out);
    }
    expect(sink.text() == "192.168.4.1 AA:BB:CC:DD:EE:FF 0x7F 2.500 true auto -12 34 0102 off|auto|on");

    BufferOutput cliSink;
    OutputWriter cliOut{cliSink, false};
    Device device;
    expect(kCli.dispatch("net ip 192.0.2.1", cliOut) == Status::Ok);
    expect(kCli.dispatch("net tx 0xA1B2 x y", cliOut) == Status::Ok);
    expect(kCli.dispatch("dev port 443", cliOut, device) == Status::Ok);
    expect(kCli.dispatch(R"(dev host "esp-\"1")", cliOut, device) == Status::InvalidArgs);
    expect(kCli.dispatch("dev host esp-1", cliOut, device) == Status::Ok);
    expect(kCli.dispatch("dev rpm 1500", cliOut, device) == Status::Ok);
    expect(kCli.dispatch("mode auto yes", cliOut) == Status::InvalidArgs);
    expect(kCli.dispatch("nope", cliOut) == Status::NotFound);
    expect((device.port == 443U) && (device.rpm == 1500) && (std::string_view{device.host} == "esp-1"));
    expect(cliSink.text().starts_with("192.0.2.1/24 A1B2 2 port = 443\r\nerror: argument 1 'esp-\"1' is not a valid"));
    std::size_t candidates = 0U;
    const auto count = [&candidates](std::string_view /*candidate*/) noexcept { ++candidates; };
    const std::array<std::string_view, 1U> path{"mode"};
    kCli.enumerateCompletions(path, "", CompletionSink{count});
    expect(candidates == 3U);

    // Slice 3: the packed history ring, the VT100 editor and both Console configs.
    History<FullConfig> hist;
    expect(hist.push("first command"));
    expect(hist.push("second command"));
    expect(hist.count() == 2U);
    std::array<char, FullConfig.maxLineLength> recall{};
    std::size_t recallLen{0U};
    expect(hist.navigateUp("", recall, recallLen) && (std::string_view{recall.data(), recallLen} == "second command"));
    expect(hist.navigateUp("second command", recall, recallLen) &&
           (std::string_view{recall.data(), recallLen} == "first command"));
    expect(hist.navigateDown(recall, recallLen) && (std::string_view{recall.data(), recallLen} == "second command"));
    std::array<char, FullConfig.maxLineLength> walk{};
    std::size_t walked{0U};
    const auto counter = [&walked](std::size_t, std::string_view) noexcept { ++walked; };
    hist.forEach(walk, FunctionRef<void(std::size_t, std::string_view)>{counter});
    expect(walked == 2U);
    hist.clear();
    expect(hist.count() == 0U);

    BufferOutput editorSink;
    LineEditor<FullConfig> editor;
    const auto up = [&hist](std::string_view current, std::span<char> buffer, std::size_t& length) noexcept {
        return hist.navigateUp(current, buffer, length);
    };
    const auto down = [&hist](std::span<char> buffer, std::size_t& length) noexcept {
        return hist.navigateDown(buffer, length);
    };
    const auto leave = [&hist]() noexcept { hist.detach(); };
    const HistoryHooks hooks{HistoryUpFn{up}, HistoryDownFn{down}, HistoryDetachFn{leave}};
    const auto enumerate = [](detail::Words done, std::string_view prefix, CompletionSink emit) noexcept {
        static_cast<void>(done);
        detail::emitIfPrefix("visible", prefix, true, emit);
    };
    const CompleteHooks complete{CompleteEnumerateFn{enumerate}};
    std::array<std::string_view, FullConfig.maxTokens> wordScratch{};
    std::array<char, FullConfig.maxLineLength> charScratch{};
    EditParams editParams{};
    editParams.out = &editorSink;
    editParams.history = &hooks;
    editParams.complete = &complete;
    editParams.wordScratch = wordScratch;
    editParams.charScratch = charScratch;
    editParams.prompt = "> ";
    expect(hist.push("typed earlier"));
    for (const char c : std::string_view{"vis"}) {
        expect(editor.feed(static_cast<std::uint8_t>(c), editParams) == LineEvent::None);
    }
    expect(editor.feed(0x09U, editParams) == LineEvent::None);  // Tab completes "visible"
    expect(editor.line() == "visible ");
    expect(editor.feed(0x1BU, editParams) == LineEvent::None);  // ESC [ A: recall the newest entry
    expect(editor.feed('[', editParams) == LineEvent::None);
    expect(editor.feed('A', editParams) == LineEvent::None);
    expect(editor.line() == "typed earlier");
    expect(editor.feed(0x03U, editParams) == LineEvent::Cancelled);  // Ctrl-C

    BufferOutput fullSink;
    Console<FullConfig> full;
    full.setOutput(fullSink);
    expect(full.add(kCli, device));
    expect(full.add(kConsoleCmd));
    expect(full.execute("dev port 1024") == Status::Ok);
    expect(device.port == 1024U);
    expect(full.execute("help") == Status::Ok);
    expect(std::string_view{fullSink.text()}.find("  help  ") != std::string_view::npos);
    expect(full.execute("history") == Status::Ok);
    expect(full.execute("nope") == Status::NotFound);
    for (const char c : std::string_view{"mode on\r"}) {
        full.feed(static_cast<std::uint8_t>(c));
    }
    expect(full.history().count() == 1U);
    expect(full.poll() == 0U);
    std::array<std::uint8_t, 1U> cr{{'\r'}};
    full.feed(std::span<const std::uint8_t>{cr});

    BufferOutput minimalSink;
    Console<MinimalConfig> minimal{":"};
    minimal.setOutput(minimalSink);
    expect(minimal.add(kPlainCli));
    expect(minimal.execute("status") == Status::Ok);
    expect(minimal.execute("help status") == Status::Ok);
    expect(std::string_view{minimalSink.text()}.find("usage: status") != std::string_view::npos);
    expect(minimal.execute("status") == Status::Ok);
    for (const char c : std::string_view{"stat"}) {
        minimal.feed(static_cast<std::uint8_t>(c));
    }
    minimal.feed(0x7FU);  // backspace
    minimal.feed('\r');
    expect(minimal.poll() == 0U);
    minimal.printPrompt();
    expect(std::string_view{minimalSink.text()}.find('\x1b') == std::string_view::npos);

    std::fputs(failures == 0 ? "zero-heap binary: all modules exercised, results correct\n"
                             : "zero-heap binary: WRONG RESULTS\n",
               stdout);
    return failures;
}
