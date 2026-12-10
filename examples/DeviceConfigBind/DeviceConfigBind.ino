// DeviceConfigBind: a comprehensive showcase of ConsoleCore's compile-time checked
// argument validators and Bind()-to-a-struct-field, driven over Arduino Serial.
// Exercises: Bind (mutable + .onChange + .readOnly), Int (.range/.step/.oneOf),
// Float, Bool, Str (.len/.charset), Enum<E>, ConsoleCore::IPv4 (qualified: Arduino
// declares a global IPv4), MacAddr, HexBytes<N>, Opt(...).defaulted(...), Variadic,
// Custom<T> with a Tab completer, and a member-function handler.
#include <Arduino.h>

#include <ConsoleCore.h>
#include <ConsoleCore/ArduinoStream.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace {

enum class LogLevel : std::uint8_t { Debug, Info, Warn, Error };

std::uint32_t gGainSets = 0U;

// The Custom argument's parse / validate / complete sides (plain function pointers).
std::optional<std::uint8_t> parseDuty(std::string_view text) noexcept {
    if (text.empty() || text.back() != '%') {
        return std::nullopt;
    }
    return ConsoleCore::parseInt<std::uint8_t>(text.substr(0U, text.size() - 1U));
}

bool dutyAllowed(const std::uint8_t& /*value*/) noexcept { return true; }

void dutyChoices(std::string_view prefix, ConsoleCore::CompletionSink emit) noexcept {
    for (const std::string_view choice :
         {std::string_view{"25%"}, std::string_view{"50%"}, std::string_view{"75%"}}) {
        if ((choice.size() >= prefix.size()) && (choice.substr(0U, prefix.size()) == prefix)) {
            emit(choice);
        }
    }
}

void onGain(const float& /*value*/) noexcept { ++gGainSets; }

struct Device {
    std::uint16_t port = 8080U;
    float gain = 1.0F;
    bool enabled = true;
    char host[24] = "esp32";
    ConsoleCore::IPv4Addr ip{};
    ConsoleCore::MacAddress mac{};
    LogLevel level = LogLevel::Info;
    std::uint8_t duty = 50U;
    std::uint8_t secret = 7U;
    std::int32_t rpm = 0;

    void setRpm(std::int32_t value) noexcept { rpm = value; }
};

Device gDev{};

}  // namespace

template <>
struct ConsoleCore::EnumTraits<LogLevel> {
    static constexpr auto entries = makeEnumMap<LogLevel>(
        {{LogLevel::Debug, "debug"}, {LogLevel::Info, "info"}, {LogLevel::Warn, "warn"}, {LogLevel::Error, "error"}});
};

namespace {

using namespace ConsoleCore;

constexpr auto kCli = CommandSet(
    Group("net", "Network",
          Cmd("ip", "IPv4 with an optional mask",
              Args(ConsoleCore::IPv4("addr"),
                   Opt(ConsoleCore::IPv4("mask")).defaulted(IPv4Addr{{255U, 255U, 255U, 0U}})),
              [](OutputWriter& o, IPv4Addr addr, IPv4Addr mask) { o.println(addr, " / ", mask); }),
          Cmd("link", "MAC + raw payload + tags",
              Args(MacAddr("mac"), HexBytes<8U>("data").len(1, 8), Variadic("tags").maxCount(3)),
              [](OutputWriter& o, MacAddress mac, const FixedBytes<8U>& data, std::span<const std::string_view> tags) {
                  o.writeMac(mac);
                  o.putChar(' ');
                  o.writeHexBytes(data.span());
                  o.println(" tags=", tags.size());
              })),
    Group("cfg", "Config",
          Bind("port", "TCP port", &Device::port, Int<std::uint16_t>("port").range(1, 65535).step(1)),
          Bind("gain", "Gain", &Device::gain, Float<float>("gain").range(-10.0F, 10.0F)).onChange(&onGain),
          Bind("en", "Enabled", &Device::enabled, Bool("enabled")),
          Bind("host", "Hostname", &Device::host, Str("host").len(1, 23).charset(Charset::Hostname)),
          Bind("ip", "Address", &Device::ip, ConsoleCore::IPv4("ip")),
          Bind("mac", "Address", &Device::mac, MacAddr("mac")),
          Bind("level", "Log level", &Device::level, Enum<LogLevel>("level")),
          Bind("duty", "Duty", &Device::duty,
               Custom<std::uint8_t>("duty", &parseDuty, &dutyAllowed, "0..100%").completer(&dutyChoices)),
          Bind("secret", "Read-only", &Device::secret, Int<std::uint8_t>("secret").oneOf(1, 2, 7)).readOnly()),
    Group("adv", "Advanced", Cmd("rpm", "Set RPM", Args(Int<std::int32_t>("rpm").range(-6000, 6000).step(50)),
                                    &Device::setRpm)));

ArduinoStreamAdapter serialIo{Serial};
Console<FullConfig> console{"> "};

}  // namespace

void setup() {
    Serial.begin(115200);
    OutputWriter banner{serialIo, false};
    banner.println("ConsoleCore ", CONSOLE_CORE_VERSION, " device config demo");
    attach(console, serialIo);
    console.add(kCli, gDev);
    console.printPrompt();
}

void loop() { static_cast<void>(console.poll()); }
