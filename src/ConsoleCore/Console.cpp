#include "Console.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>

#include "Command.h"
#include "CommandLine.h"
#include "Config.h"
#include "LineEditor.h"
#include "Output.h"

namespace ConsoleCore::detail {

namespace {

constexpr std::string_view kHelpName{"help"};
constexpr std::string_view kHistoryName{"history"};
constexpr std::string_view kClearName{"clear"};
constexpr std::string_view kHelpUsage{"help [cmd [subcmd]]"};
constexpr std::string_view kHistoryUsage{"history [clear]"};
constexpr std::string_view kHelpRowHelp{"List commands (help [cmd [subcmd]])"};
constexpr std::string_view kHistoryRowHelp{"Show or clear history (history [clear])"};
constexpr std::size_t kColumnGap{2U};

[[nodiscard]] bool isSpace(char c) noexcept { return (c == ' ') || (c == '\t'); }

[[nodiscard]] bool isBlank(std::string_view text) noexcept { return std::ranges::all_of(text, &isSpace); }

// A registered command reachable by its top-level name. `root` is where a group
// descent starts: the CommandTable node when the entry is a transparent table
// (its own name is empty, so its children are the top-level names), or the node
// itself otherwise.
struct Target {
    Node node{};
    Node root{};
    void* context{nullptr};
    bool found{false};
    bool transparent{false};
};

[[nodiscard]] Target findTop(std::span<const ConsoleEntry> entries, std::string_view name) noexcept {
    for (const ConsoleEntry& entry : entries) {
        const Node node = entry.nodeOf(entry.self);
        if (node.name.empty()) {
            const std::optional<Node> child = findChild(node, name);
            if (child.has_value()) {
                return Target{
                    .node = *child, .root = node, .context = entry.context, .found = true, .transparent = true};
            }
        } else if (node.name == name) {
            return Target{.node = node, .root = node, .context = entry.context, .found = true};
        }
    }
    return Target{};
}

using NameEmit = FunctionRef<void(std::string_view name, std::string_view help)>;

// Calls emit once per top-level name: the flattened children of a transparent
// CommandTable, the name of every direct entry, then the built-ins this config
// enables.
void forEachTopName(std::span<const ConsoleEntry> entries, const ConsoleConfig& cfg, NameEmit emit) noexcept {
    for (const ConsoleEntry& entry : entries) {
        const Node node = entry.nodeOf(entry.self);
        if (node.name.empty()) {
            const std::size_t count = node.ops->count(node.self);
            for (std::size_t i{0U}; i < count; ++i) {
                const Node child = node.ops->child(node.self, i);
                emit(child.name, child.help);
            }
        } else {
            emit(node.name, node.help);
        }
    }
    if (cfg.enableHelp) {
        emit(kHelpName, kHelpRowHelp);
    }
    if (cfg.enableHistory) {
        emit(kHistoryName, kHistoryRowHelp);
    }
}

struct RowPrinter {
    OutputWriter* out{nullptr};  // null during the width pass
    mutable std::size_t width{0U};

    void operator()(std::string_view name, std::string_view help) const noexcept {
        if (out == nullptr) {
            width = (name.size() > width) ? name.size() : width;
            return;
        }
        out->write("  ");
        out->write(name);
        for (std::size_t pad{name.size()}; pad < (width + kColumnGap); ++pad) {
            out->putChar(' ');
        }
        out->write(help);
        out->newline();
    }
};

void writeHelpTable(std::span<const ConsoleEntry> entries, const ConsoleConfig& cfg, OutputWriter& out) noexcept {
    const RowPrinter measurer{};
    forEachTopName(entries, cfg, NameEmit{measurer});
    const RowPrinter printer{.out = &out, .width = measurer.width};
    forEachTopName(entries, cfg, NameEmit{printer});
}

struct PrefixEmitter {
    std::string_view prefix;
    CompletionSink emit;

    void operator()(std::string_view name, std::string_view /*help*/) const noexcept {
        emitIfPrefix(name, prefix, true, emit);
    }
};

// `help <cmd> [subcmd ...]`: descends groups while the words match, then prints
// the group's children or the leaf's usage line.
[[nodiscard]] Status writeTargetHelp(const Target& target, Words path, OutputWriter& out) noexcept {
    Node node = target.node;
    std::size_t depth{1U};
    while (isGroup(node) && (depth < path.size())) {
        const std::optional<Node> child = findChild(node, path[depth]);
        if (!child.has_value()) {
            return reportUnknown(out, path[depth]);
        }
        node = *child;
        ++depth;
    }
    if (isGroup(node)) {
        writeGroupHelp(node, out);
        return Status::Ok;
    }
    writeLeafUsage(node, path.first(depth), out);
    return Status::Ok;
}

// Splits on spaces and tabs with no quote or escape handling: the Minimal path,
// so no unescapeToken code reaches the binary.
[[nodiscard]] std::optional<Words> splitPlain(std::string_view line, std::span<std::string_view> words) noexcept {
    std::size_t count{0U};
    std::size_t i{0U};
    while ((i < line.size()) && (count < words.size())) {
        while ((i < line.size()) && isSpace(line[i])) {
            ++i;
        }
        const std::size_t start = i;
        while ((i < line.size()) && !isSpace(line[i])) {
            ++i;
        }
        if (i > start) {
            words[count] = line.substr(start, i - start);
            ++count;
        }
    }
    // Fail closed: with the token array full, any further non-space text is a silently
    // dropped word, so the whole line is rejected like the quoted path does.
    while ((i < line.size()) && isSpace(line[i])) {
        ++i;
    }
    if (i < line.size()) {
        return std::nullopt;
    }
    return words.first(count);
}

// usageText and summaryText are both views of literal text, in a fixed order.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void writeBuiltinHelp(OutputWriter& out, std::string_view usageText, std::string_view summaryText) noexcept {
    out.write("usage: ");
    out.write(usageText);
    out.newline();
    out.write("  ");
    out.write(summaryText);
    out.newline();
}

[[nodiscard]] Status reportHistoryArgs(OutputWriter& out, std::string_view word) noexcept {
    writeError(out);
    out.write("unknown argument '");
    out.write(word);
    out.putChar('\'');
    out.newline();
    return Status::InvalidArgs;
}

struct HistoryPrinter {
    OutputWriter* out{nullptr};

    void operator()(std::size_t index, std::string_view text) const noexcept {
        out->write("  ");
        out->writeUnsigned(static_cast<std::uint32_t>(index));
        out->write("  ");
        out->write(text);
        out->newline();
    }
};

[[nodiscard]] Status runHistory(const HistoryAccess& history, Words args, std::span<char> scratch,
                                OutputWriter& out) noexcept {
    if (args.empty()) {
        const HistoryPrinter printer{&out};
        history.forEach(history.self, scratch, FunctionRef<void(std::size_t, std::string_view)>{printer});
        return Status::Ok;
    }
    if ((args.size() == 1U) && (args.front() == kClearName)) {
        history.clear(history.self);
        out.write("history cleared");
        out.newline();
        return Status::Ok;
    }
    return reportHistoryArgs(out, args.front());
}

// True when `name` collides with a built-in this config reserves or with a name
// already taken by another registered entry.
[[nodiscard]] bool nameAvailable(std::span<const ConsoleEntry> entries, std::uint8_t count, std::string_view name,
                                 const ConsoleConfig& cfg) noexcept {
    if (cfg.enableHelp && (name == kHelpName)) {
        return false;
    }
    if (cfg.enableHistory && (name == kHistoryName)) {
        return false;
    }
    for (const ConsoleEntry& other : entries.first(count)) {
        const Node node = other.nodeOf(other.self);
        if (node.name.empty()) {
            const std::size_t childCount = node.ops->count(node.self);
            for (std::size_t i{0U}; i < childCount; ++i) {
                if (node.ops->child(node.self, i).name == name) {
                    return false;
                }
            }
        } else if (node.name == name) {
            return false;
        }
    }
    return true;
}

// The shared tail of both execution paths: built-ins first, then dispatch.
[[nodiscard]] Status runWords(std::span<const ConsoleEntry> entries, Words parsed, const HistoryAccess& history,
                              const ConsoleConfig& cfg, std::span<char> scratch, OutputWriter& writer) noexcept {
    if (cfg.enableHelp && (parsed.front() == kHelpName)) {
        const Words rest = parsed.subspan(1U);
        if (rest.empty()) {
            writeHelpTable(entries, cfg, writer);
            return Status::Ok;
        }
        if (rest.front() == kHelpName) {
            writeBuiltinHelp(writer, kHelpUsage, kHelpRowHelp);
            return Status::Ok;
        }
        if (cfg.enableHistory && (rest.front() == kHistoryName)) {
            writeBuiltinHelp(writer, kHistoryUsage, kHistoryRowHelp);
            return Status::Ok;
        }
        const Target target = findTop(entries, rest.front());
        if (!target.found) {
            return reportUnknown(writer, rest.front());
        }
        return writeTargetHelp(target, rest, writer);
    }
    if (cfg.enableHistory && (parsed.front() == kHistoryName)) {
        return runHistory(history, parsed.subspan(1U), scratch, writer);
    }
    const Target target = findTop(entries, parsed.front());
    if (!target.found) {
        return reportUnknown(writer, parsed.front());
    }
    const Words rest = parsed.subspan(1U);
    if (isGroup(target.node)) {
        if (rest.empty() && !target.transparent) {
            return reportNeedsSubcommand(writer, target.node);
        }
        return dispatchWords(target.root, target.transparent ? parsed : rest, writer, target.context);
    }
    return target.node.ops->run(target.node.self, rest, writer, target.context);
}

}  // namespace

void NullOutput::write(std::string_view /*data*/) noexcept {}

std::uint8_t consolePromptLen(std::string_view prompt) noexcept {
    return (prompt.size() <= 255U) ? static_cast<std::uint8_t>(prompt.size()) : 255U;
}

void consolePrintPrompt(IOutput* out, std::string_view prompt, bool color) noexcept {
    if (out == nullptr) {
        return;
    }
    OutputWriter writer{*out, color};
    writer.setColor(Color::Cyan);
    writer.write(prompt);
    writer.setColor(Color::Reset);
}

bool consoleAdd(std::span<ConsoleEntry> entries, std::uint8_t& count, const ConsoleEntry& entry,
                const ConsoleConfig& cfg) noexcept {
    if (count >= entries.size()) {
        return false;
    }
    const Node node = entry.nodeOf(entry.self);
    if (node.name.empty()) {
        const std::size_t childCount = node.ops->count(node.self);
        for (std::size_t i{0U}; i < childCount; ++i) {
            if (!nameAvailable(entries, count, node.ops->child(node.self, i).name, cfg)) {
                return false;
            }
        }
    } else if (!nameAvailable(entries, count, node.name, cfg)) {
        return false;
    }
    entries[count] = entry;
    ++count;
    return true;
}

Status consoleExecuteQuoted(std::span<const ConsoleEntry> entries, std::string_view line, std::span<Token> tokens,
                            std::span<std::string_view> words, std::span<char> scratch, const HistoryAccess& history,
                            const ConsoleConfig& cfg, IOutput* out) noexcept {
    NullOutput fallback;
    OutputWriter writer{(out != nullptr) ? *out : fallback, cfg.enableAnsiColor};
    if (isBlank(line)) {
        return Status::Ok;
    }
    std::size_t count{0U};
    const TokenizeError error = tokenizeLine(line, tokens, count);
    if (error == TokenizeError::UnterminatedQuote) {
        return reportLineError(writer, "unterminated quote");
    }
    if (error == TokenizeError::TooManyTokens) {
        return reportLineError(writer, "too many words");
    }
    std::size_t used{0U};
    for (std::size_t i{0U}; i < count; ++i) {
        const std::optional<std::string_view> text = unescapeToken(tokens[i], scratch.subspan(used));
        if (!text.has_value()) {
            return reportLineError(writer, "line too long");
        }
        words[i] = *text;
        used += tokens[i].escaped ? text->size() : 0U;
    }
    return runWords(entries, words.first(count), history, cfg, scratch, writer);
}

Status consoleExecutePlain(std::span<const ConsoleEntry> entries, std::string_view line,
                           std::span<std::string_view> words, std::span<char> scratch, const HistoryAccess& history,
                           const ConsoleConfig& cfg, IOutput* out) noexcept {
    NullOutput fallback;
    OutputWriter writer{(out != nullptr) ? *out : fallback, cfg.enableAnsiColor};
    if (isBlank(line)) {
        return Status::Ok;
    }
    const std::optional<Words> parsed = splitPlain(line, words);
    if (!parsed.has_value()) {
        return reportLineError(writer, "too many words");
    }
    return runWords(entries, *parsed, history, cfg, scratch, writer);
}

void consoleEnumerate(std::span<const ConsoleEntry> entries, Words completed, std::string_view prefix,
                      CompletionSink emit, const ConsoleConfig& cfg) noexcept {
    if (completed.empty()) {
        const PrefixEmitter filter{.prefix = prefix, .emit = emit};
        forEachTopName(entries, cfg, NameEmit{filter});
        return;
    }
    if (cfg.enableHelp && (completed.front() == kHelpName)) {
        if (completed.size() == 1U) {
            const PrefixEmitter filter{.prefix = prefix, .emit = emit};
            forEachTopName(entries, cfg, NameEmit{filter});
            return;
        }
        // `help <cmd> [sub ...] <Tab>`: descend groups while the words match; a leaf
        // or an unknown word takes no completion.
        const Target target = findTop(entries, completed[1U]);
        if (!target.found) {
            return;
        }
        Node node = target.node;
        for (const std::string_view word : completed.subspan(2U)) {
            if (!isGroup(node)) {
                return;
            }
            const std::optional<Node> child = findChild(node, word);
            if (!child.has_value()) {
                return;
            }
            node = *child;
        }
        if (!isGroup(node)) {
            return;
        }
        const std::size_t childCount = node.ops->count(node.self);
        for (std::size_t i{0U}; i < childCount; ++i) {
            emitIfPrefix(node.ops->child(node.self, i).name, prefix, true, emit);
        }
        return;
    }
    if (cfg.enableHistory && (completed.front() == kHistoryName)) {
        if (completed.size() == 1U) {
            emitIfPrefix(kClearName, prefix, true, emit);
        }
        return;
    }
    const Target target = findTop(entries, completed.front());
    if (!target.found) {
        return;
    }
    completeWords(target.root, target.transparent ? completed : completed.subspan(1U), prefix, emit);
}

}  // namespace ConsoleCore::detail
