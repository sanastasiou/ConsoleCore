// positive control: must compile cleanly
#include <cstdint>

#include "ConsoleCore.h"

enum class Level : std::uint8_t { Low, High };

template <>
struct ConsoleCore::EnumTraits<Level> {
    static constexpr auto entries = makeEnumMap<Level>({{Level::Low, "low"}, {Level::High, "high"}});
};

constexpr ConsoleCore::ConsoleConfig kCustom =
    ConsoleCore::validateConfig(ConsoleCore::ConsoleConfig{.maxLineLength = 64U, .historyBytes = 66U});

struct Device {
    std::uint16_t port{80U};
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,hicpp-avoid-c-arrays,modernize-avoid-c-arrays)
    char host[8]{"node"};
};

// The valid counterpart of every compile-fail case.
[[maybe_unused]] constexpr auto kCli = ConsoleCore::CommandSet(
    ConsoleCore::Group(
        "net", "Network",
        ConsoleCore::Cmd(
            "p", "Port",
            ConsoleCore::Args(ConsoleCore::Int<std::uint16_t>("p").range(1, 65535).step(1),
                              ConsoleCore::Opt(ConsoleCore::Int<std::uint8_t>("pin").oneOf(2, 4)),
                              ConsoleCore::Opt(ConsoleCore::Float<float>("r").range(0.0F, 1.0F)).defaulted(0.5F),
                              ConsoleCore::Variadic("rest").minCount(0).maxCount(2)),
            [](std::uint16_t, std::optional<std::uint8_t>, float, std::span<const std::string_view>) {}),
        ConsoleCore::Cmd("d", "Data",
                         ConsoleCore::Args(ConsoleCore::HexBytes<8U>("d").len(1, 8), ConsoleCore::Str("s").len(1, 8),
                                           ConsoleCore::Enum<Level>("l")),
                         [](const ConsoleCore::FixedBytes<8U>&, std::string_view, Level) {})),
    ConsoleCore::Bind("port", "Port", &Device::port, ConsoleCore::Int<std::uint16_t>("port")),
    ConsoleCore::Bind("host", "Host", &Device::host, ConsoleCore::Str("host").len(1, 7)));

int main() {
    std::uint64_t capture = 7U;
    const ConsoleCore::StaticCallback<std::uint64_t(), 8U> cb{[capture]() noexcept { return capture; }};
    const auto view = [](int v) noexcept { return v; };
    const ConsoleCore::FunctionRef<int(int)> ref{view};
    const ConsoleCore::FunctionRef<int(int)> copy{static_cast<const ConsoleCore::FunctionRef<int(int)>&&>(ref)};
    return (cb() == 7U) && (kCustom.maxLineLength == 64U) && (copy(0) == 0) ? 0 : 1;
}
