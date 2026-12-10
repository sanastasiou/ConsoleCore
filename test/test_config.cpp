#include "ConsoleCore/Config.h"
#include "test_harness.h"

using ConsoleCore::ConfigError;
using ConsoleCore::ConsoleConfig;

namespace {

constexpr ConsoleConfig kHistoryEdge = ConsoleCore::validateConfig(ConsoleConfig{
    .maxLineLength = 16U,
    .maxTokens = 2U,
    .maxCommands = 1U,
    .historyBytes = 18U,
    .historyMaxEntries = 1U,
    .callbackInlineBytes = 0U,
    .maxBytesPerPoll = 1U,
});

static_assert(ConsoleCore::FullConfig.maxLineLength == 128U);
static_assert(ConsoleCore::FullConfig.historyBytes == 384U);
static_assert(ConsoleCore::FullConfig.enableHistory);
static_assert(ConsoleCore::MinimalConfig.maxLineLength == 96U);
static_assert(!ConsoleCore::MinimalConfig.enableHistory);
static_assert(ConsoleCore::MinimalConfig.callbackInlineBytes == 0U);
static_assert(kHistoryEdge.historyBytes == 18U);
static_assert(ConsoleCore::checkConfig(ConsoleConfig{}) == ConfigError::None);
static_assert(ConsoleCore::checkConfig(ConsoleConfig{.maxTokens = 1U}) == ConfigError::MaxTokensBelow2);

// Wide-frame safety: a uint16_t length field needs 4 framing bytes, not 2.
static_assert(ConsoleCore::detail::historyFrameBytes(254U) == 2U);
static_assert(ConsoleCore::detail::historyFrameBytes(255U) == 4U);
static_assert(ConsoleCore::checkConfig(ConsoleConfig{.maxLineLength = 254U, .historyBytes = 256U}) ==
              ConfigError::None);  // narrow boundary
static_assert(ConsoleCore::checkConfig(ConsoleConfig{.maxLineLength = 254U, .historyBytes = 255U}) ==
              ConfigError::HistoryBytesTooSmall);
static_assert(ConsoleCore::checkConfig(ConsoleConfig{.maxLineLength = 255U, .historyBytes = 259U}) ==
              ConfigError::None);  // wide boundary
static_assert(ConsoleCore::checkConfig(ConsoleConfig{.maxLineLength = 255U, .historyBytes = 258U}) ==
              ConfigError::HistoryBytesTooSmall);

}  // namespace

TEST_CASE(config_presets_match_rfc_defaults) {
    constexpr ConsoleConfig defaults{};
    CHECK(defaults.maxTokens == 16U);
    CHECK(defaults.maxCommands == 24U);
    CHECK(defaults.historyMaxEntries == 10U);
    CHECK(defaults.callbackInlineBytes == 16U);
    CHECK(defaults.maxBytesPerPoll == 64U);
    CHECK(defaults.enableLineEditing && defaults.enableTabComplete && defaults.enableAnsiColor);
    CHECK(defaults.enableHelp && defaults.enableQuotedArgs);
    CHECK(ConsoleCore::MinimalConfig.maxTokens == 8U);
    CHECK(!ConsoleCore::MinimalConfig.enableAnsiColor);
    CHECK(kHistoryEdge.maxLineLength == 16U);
}

TEST_CASE(config_check_reports_each_rule_at_runtime) {
    ConsoleConfig cfg{};  // non-constexpr: these calls run (and are measured) at runtime
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::None);
    CHECK(ConsoleCore::checkConfig(ConsoleCore::MinimalConfig) == ConfigError::None);
    CHECK(ConsoleCore::checkConfig(kHistoryEdge) == ConfigError::None);

    cfg.maxLineLength = 15U;
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::MaxLineLengthBelow16);
    cfg = ConsoleConfig{};
    cfg.maxTokens = 1U;
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::MaxTokensBelow2);
    cfg = ConsoleConfig{};
    cfg.maxCommands = 0U;
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::MaxCommandsZero);
    cfg = ConsoleConfig{};
    cfg.maxBytesPerPoll = 0U;
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::MaxBytesPerPollZero);
    cfg = ConsoleConfig{};
    cfg.historyMaxEntries = 0U;
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::HistoryWithoutEntries);
    cfg = ConsoleConfig{};
    cfg.historyBytes = 129U;  // maxLineLength 128 + 2-byte frame needs 130
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::HistoryBytesTooSmall);

    // Wide-frame boundary exercised at runtime so historyFrameBytes' wide branch is covered.
    cfg = ConsoleConfig{};
    cfg.maxLineLength = 255U;
    cfg.historyBytes = 258U;  // 255 + 4-byte frame needs 259
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::HistoryBytesTooSmall);
    cfg.historyBytes = 259U;
    CHECK(ConsoleCore::checkConfig(cfg) == ConfigError::None);
    CHECK(ConsoleCore::detail::historyFrameBytes(static_cast<std::uint16_t>(cfg.maxLineLength)) == 4U);
}
