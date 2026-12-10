// BasicUsage: an interactive zero-heap console on ConsoleCore v2 (Slice 4).
// Console<FullConfig> brings the VT100 line editor, the packed history ring, Tab
// completion and the `help` / `history` built-ins to a plain Arduino Serial port,
// bound through the strictly-opt-in ArduinoStreamAdapter (no hand-rolled glue).
// Type e.g.:  help   |   help net   |   net ip 192.168.4.1   |   cfg port 443
//             cfg log warn   |   history   |   history clear   |   Up / Down recall
#include <Arduino.h>

#include <ConsoleCore.h>
#include <ConsoleCore/ArduinoStream.h>

#include <cstdint>

namespace {

enum class LogLevel : std::uint8_t { Debug, Info, Warn, Error };

// hostname is capped at 23 chars (24 bytes with the NUL) so the whole static
// footprint of this sketch stays inside the 1024 B RAM budget on esp32c3, where
// the 4-byte Stream pointer now held by ArduinoStreamAdapter used to fit exactly.
struct DeviceConfig {
    std::uint16_t port = 8080U;
    LogLevel logLevel = LogLevel::Info;
    bool dhcp = true;
    char hostname[24] = "esp32-node";
};

DeviceConfig gCfg{};
ConsoleCore::ArduinoStreamAdapter serialIo{Serial};
ConsoleCore::Console<ConsoleCore::FullConfig> console{"> "};

}  // namespace

template <>
struct ConsoleCore::EnumTraits<LogLevel> {
    static constexpr auto entries = makeEnumMap<LogLevel>(
        {{LogLevel::Debug, "debug"}, {LogLevel::Info, "info"}, {LogLevel::Warn, "warn"}, {LogLevel::Error, "error"}});
};

namespace {

using namespace ConsoleCore;

// Flash-resident command tree; names, ranges and handler types are checked at
// compile time, and the member bindings run on the one DeviceConfig object.
constexpr auto kCli = CommandSet(
    Group(
        "net", "Network tools",
        Cmd("ip", "Show an IPv4 address with its mask",
            // Qualified: Arduino's IPAddress.h declares a global enumerator named IPv4.
            Args(ConsoleCore::IPv4("addr"), Opt(ConsoleCore::IPv4("mask")).defaulted(IPv4Addr{{255U, 255U, 255U, 0U}})),
            [](OutputWriter& o, IPv4Addr addr, IPv4Addr mask) { o.println(addr, " mask ", mask); }),
        Cmd("add", "Add two integers", Args(Int<std::int32_t>("a"), Int<std::int32_t>("b")),
            [](OutputWriter& o, std::int32_t a, std::int32_t b) { o.println("sum = ", std::int64_t{a} + b); })),
    Group("cfg", "Device configuration",
          Bind("port", "TCP listen port", &DeviceConfig::port, Int<std::uint16_t>("port").range(1, 65535)),
          Bind("log", "Minimum log level", &DeviceConfig::logLevel, Enum<LogLevel>("level")),
          Bind("dhcp", "DHCP client", &DeviceConfig::dhcp, Bool("enabled")),
          Bind("host", "Device hostname", &DeviceConfig::hostname,
               Str("host").len(1, 23).charset(Charset::Hostname))));

}  // namespace

void setup() {
    Serial.begin(115200);
    ConsoleCore::OutputWriter banner{serialIo, false};
    banner.println("ConsoleCore ", CONSOLE_CORE_VERSION, " - type 'help'");
    ConsoleCore::attach(console, serialIo);
    console.add(kCli, gCfg);
    console.printPrompt();
}

void loop() {
    // Reads at most FullConfig.maxBytesPerPoll bytes per call: watchdog-safe.
    static_cast<void>(console.poll());
}
