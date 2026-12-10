#ifndef CONSOLECORE_CONFIG_H
#define CONSOLECORE_CONFIG_H

#include <cstdint>

namespace ConsoleCore {

struct ConsoleConfig {
    std::uint16_t maxLineLength{128U};
    std::uint8_t maxTokens{16U};
    std::uint8_t maxCommands{24U};
    std::uint16_t historyBytes{384U};
    std::uint8_t historyMaxEntries{10U};
    std::uint8_t callbackInlineBytes{16U};
    std::uint8_t maxBytesPerPoll{64U};
    bool enableLineEditing{true};
    bool enableHistory{true};
    bool enableTabComplete{true};
    bool enableAnsiColor{true};
    bool enableHelp{true};
    bool enableQuotedArgs{true};
};

namespace detail {

// Declared, never defined, never constexpr: a consteval evaluation that reaches
// one of them is not a constant expression, so the compiler reports the
// function name as the error. Works under -fno-exceptions.
void config_error_maxLineLength_below_16() noexcept;
void config_error_maxTokens_below_2() noexcept;
void config_error_maxCommands_is_zero() noexcept;
void config_error_maxBytesPerPoll_is_zero() noexcept;
void config_error_history_without_entries() noexcept;
void config_error_historyBytes_below_maxLineLength_plus_2() noexcept;
void config_error_historyBytes_below_maxLineLength_plus_4() noexcept;

inline constexpr std::uint16_t kMinLineLength{16U};
inline constexpr std::uint8_t kMinTokens{2U};

// Leading + trailing length bytes for a history entry. Bidirectional length
// framing keeps a uint8_t length field up to a 254-char line; above that the
// length field widens to uint16_t, doubling the per-entry framing overhead.
[[nodiscard]] constexpr std::uint32_t historyFrameBytes(std::uint16_t maxLineLength) noexcept {
    return (maxLineLength <= 254U) ? 2U : 4U;
}

}  // namespace detail

enum class ConfigError : std::uint8_t {
    None,
    MaxLineLengthBelow16,
    MaxTokensBelow2,
    MaxCommandsZero,
    MaxBytesPerPollZero,
    HistoryWithoutEntries,
    HistoryBytesTooSmall,
};

// The one owner of the config rules; validateConfig turns its verdict into a
// compile-time diagnostic. Runtime-callable so the rules are testable.
[[nodiscard]] constexpr ConfigError checkConfig(ConsoleConfig cfg) noexcept {
    if (cfg.maxLineLength < detail::kMinLineLength) {
        return ConfigError::MaxLineLengthBelow16;
    }
    if (cfg.maxTokens < detail::kMinTokens) {
        return ConfigError::MaxTokensBelow2;
    }
    if (cfg.maxCommands == 0U) {
        return ConfigError::MaxCommandsZero;
    }
    if (cfg.maxBytesPerPoll == 0U) {
        return ConfigError::MaxBytesPerPollZero;
    }
    if (cfg.enableHistory) {
        if (cfg.historyMaxEntries == 0U) {
            return ConfigError::HistoryWithoutEntries;
        }
        if (static_cast<std::uint32_t>(cfg.historyBytes) <
            (static_cast<std::uint32_t>(cfg.maxLineLength) + detail::historyFrameBytes(cfg.maxLineLength))) {
            return ConfigError::HistoryBytesTooSmall;
        }
    }
    return ConfigError::None;
}

[[nodiscard]] consteval ConsoleConfig validateConfig(ConsoleConfig cfg) noexcept {
    const ConfigError error = checkConfig(cfg);
    if (error == ConfigError::MaxLineLengthBelow16) {
        detail::config_error_maxLineLength_below_16();
    }
    if (error == ConfigError::MaxTokensBelow2) {
        detail::config_error_maxTokens_below_2();
    }
    if (error == ConfigError::MaxCommandsZero) {
        detail::config_error_maxCommands_is_zero();
    }
    if (error == ConfigError::MaxBytesPerPollZero) {
        detail::config_error_maxBytesPerPoll_is_zero();
    }
    if (error == ConfigError::HistoryWithoutEntries) {
        detail::config_error_history_without_entries();
    }
    if (error == ConfigError::HistoryBytesTooSmall) {
        if (detail::historyFrameBytes(cfg.maxLineLength) == 4U) {
            detail::config_error_historyBytes_below_maxLineLength_plus_4();
        } else {
            detail::config_error_historyBytes_below_maxLineLength_plus_2();
        }
    }
    return cfg;
}

inline constexpr ConsoleConfig FullConfig = validateConfig(ConsoleConfig{});

inline constexpr ConsoleConfig MinimalConfig = validateConfig(ConsoleConfig{
    .maxLineLength = 96U,
    .maxTokens = 8U,
    .maxCommands = 12U,
    .historyBytes = 0U,
    .historyMaxEntries = 0U,
    .callbackInlineBytes = 0U,
    .maxBytesPerPoll = 64U,
    .enableLineEditing = false,
    .enableHistory = false,
    .enableTabComplete = false,
    .enableAnsiColor = false,
    .enableHelp = true,
    .enableQuotedArgs = false,
});

}  // namespace ConsoleCore

#endif  // CONSOLECORE_CONFIG_H
