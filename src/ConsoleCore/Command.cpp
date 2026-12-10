#include "Command.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace ConsoleCore::detail {

namespace {

constexpr std::string_view kHelpWord{"help"};
constexpr std::size_t kHelpColumnGap{2U};

}  // namespace

// The command-tree primitives declared in Command.h: shared with Console.cpp.

bool isGroup(const Node& node) noexcept { return node.ops->child != nullptr; }

void writeError(OutputWriter& out) noexcept { out.write("error: "); }

std::optional<Node> findChild(const Node& group, std::string_view name) noexcept {
    const std::size_t count = group.ops->count(group.self);
    for (std::size_t i{0U}; i < count; ++i) {
        const Node child = group.ops->child(group.self, i);
        if (child.name == name) {
            return child;
        }
    }
    return std::nullopt;
}

void writeChildren(OutputWriter& out, const Node& group) noexcept {
    const std::size_t count = group.ops->count(group.self);
    std::size_t width{0U};
    for (std::size_t i{0U}; i < count; ++i) {
        width = std::max(width, group.ops->child(group.self, i).name.size());
    }
    for (std::size_t i{0U}; i < count; ++i) {
        const Node child = group.ops->child(group.self, i);
        out.write("  ");
        out.write(child.name);
        for (std::size_t pad{child.name.size()}; pad < (width + kHelpColumnGap); ++pad) {
            out.putChar(' ');
        }
        out.write(child.help);
        out.newline();
    }
}

void writeArgUsage(OutputWriter& out, const ArgView& arg) noexcept {
    const bool required = arg.kind == ArgKind::Required;
    out.putChar(required ? '<' : '[');
    out.write(arg.name);
    out.putChar(':');
    arg.writeHint(arg.self, out);
    if (arg.kind == ArgKind::Variadic) {
        out.write("...");
    }
    out.putChar(required ? '>' : ']');
}

Status reportUnknown(OutputWriter& out, std::string_view word) noexcept {
    writeError(out);
    out.print("unknown command '", word, "' (try 'help')");
    out.newline();
    return Status::NotFound;
}

Status reportNeedsSubcommand(OutputWriter& out, const Node& group) noexcept {
    writeError(out);
    out.print("'", group.name, "' needs a subcommand:");
    out.newline();
    writeChildren(out, group);
    return Status::InvalidArgs;
}

Status reportLineError(OutputWriter& out, std::string_view message) noexcept {
    writeError(out);
    out.write(message);
    out.newline();
    return Status::InvalidArgs;
}

void writeGroupHelp(const Node& group, OutputWriter& out) noexcept {
    if (!group.name.empty()) {
        out.print(group.name, " - ", group.help);
        out.newline();
    }
    writeChildren(out, group);
}

void writeLeafUsage(const Node& leaf, Words path, OutputWriter& out) noexcept {
    out.write("usage:");
    for (const std::string_view word : path) {
        out.putChar(' ');
        out.write(word);
    }
    const std::size_t count = leaf.ops->count(leaf.self);
    for (std::size_t i{0U}; i < count; ++i) {
        out.putChar(' ');
        writeArgUsage(out, leaf.ops->arg(leaf.self, i));
    }
    out.newline();
    out.print("  ", leaf.help);
    out.newline();
}

namespace {

struct Lookup {
    Node node;
    std::size_t depth{0U};
    bool matched{true};
};

// Walks groups from root along words; stops at a leaf, at the end of words, or
// at the first word that names no child (matched = false, depth = that word).
[[nodiscard]] Lookup lookup(const Node& root, Words words) noexcept {
    Lookup result{.node = root, .depth = 0U, .matched = true};
    while (isGroup(result.node) && (result.depth < words.size())) {
        const std::optional<Node> next = findChild(result.node, words[result.depth]);
        if (!next.has_value()) {
            result.matched = false;
            return result;
        }
        result.node = *next;
        ++result.depth;
    }
    return result;
}

[[nodiscard]] Status writeHelp(const Node& root, Words words, OutputWriter& out) noexcept {
    const Lookup found = lookup(root, words);
    if (!found.matched) {
        return reportUnknown(out, words[found.depth]);
    }
    if (isGroup(found.node)) {
        writeGroupHelp(found.node, out);
        return Status::Ok;
    }
    writeLeafUsage(found.node, words.first(found.depth), out);
    return Status::Ok;
}

[[nodiscard]] bool checkArity(std::span<const ArgView> args, Words words, OutputWriter& out) noexcept {
    std::size_t required{0U};
    std::size_t fixed{0U};
    std::size_t extraMin{0U};
    std::size_t extraMax{0U};
    for (const ArgView& arg : args) {
        if (arg.kind == ArgKind::Variadic) {
            extraMin = arg.minCount;
            extraMax = arg.maxCount;
        } else {
            ++fixed;
        }
        if (arg.kind == ArgKind::Required) {
            ++required;
        }
    }
    const std::size_t given = words.size();
    if ((given < required) || ((given - required) < extraMin)) {
        writeError(out);
        out.print("missing argument ", given + 1U, ' ');
        writeArgUsage(out, args[std::min(given, args.size() - 1U)]);
        out.newline();
        return false;
    }
    if ((given > fixed) && ((given - fixed) > extraMax)) {
        const std::size_t extra = fixed + extraMax;
        writeError(out);
        out.print("unexpected argument ", extra + 1U, " '", words[extra], "'");
        out.newline();
        return false;
    }
    return true;
}

[[nodiscard]] bool allParsed(std::span<const bool> parsed, Words words, std::span<const ArgView> args,
                             OutputWriter& out) noexcept {
    const auto failed = std::ranges::find(parsed, false);
    if (failed == parsed.end()) {
        return true;
    }
    const auto index = static_cast<std::size_t>(failed - parsed.begin());
    writeError(out);
    out.print("argument ", index + 1U, " '", words[index], "' is not a valid ");
    writeArgUsage(out, args[index]);
    out.newline();
    return false;
}

[[nodiscard]] Status printBinding(OutputWriter& out, std::string_view name, VoidFn print) noexcept {
    out.print(name, " = ");
    print();
    out.newline();
    return Status::Ok;
}

}  // namespace

Status dispatchWords(const Node& root, Words words, OutputWriter& out, void* context) noexcept {
    if (words.empty()) {
        return Status::Ok;
    }
    if (words.front() == kHelpWord) {
        return writeHelp(root, words.subspan(1U), out);
    }
    const Lookup found = lookup(root, words);
    if (!found.matched) {
        return reportUnknown(out, words[found.depth]);
    }
    if (isGroup(found.node)) {
        return reportNeedsSubcommand(out, found.node);
    }
    return found.node.ops->run(found.node.self, words.subspan(found.depth), out, context);
}

Status runChecked(std::span<const ArgView> args, Words words, OutputWriter& out, StatusFn next) noexcept {
    if (!checkArity(args, words, out)) {
        return Status::InvalidArgs;
    }
    return next();
}

Status callIfParsed(std::span<const bool> parsed, Words words, std::span<const ArgView> args, OutputWriter& out,
                    StatusFn invoke) noexcept {
    if (!allParsed(parsed, words, args, out)) {
        return Status::InvalidArgs;
    }
    return invoke();
}

Status callWithContext(const void* context, OutputWriter& out, std::string_view name, StatusFn invoke) noexcept {
    if (context == nullptr) {
        writeError(out);
        out.print("'", name, "' has no bound context");
        out.newline();
        return Status::Error;
    }
    return invoke();
}

Status runBinding(std::span<const ArgView> args, Words words, OutputWriter& out, std::string_view name,
                  const BindingSteps& steps) noexcept {
    if (!checkArity(args, words, out)) {
        return Status::InvalidArgs;
    }
    if (!words.empty()) {
        const std::array<bool, 1U> parsed{steps.parse(words.front())};
        if (!allParsed(parsed, words, args, out)) {
            return Status::InvalidArgs;
        }
        steps.commit();
    }
    return printBinding(out, name, steps.print);
}

Status runReadOnly(Words words, OutputWriter& out, std::string_view name, VoidFn print) noexcept {
    if (!words.empty()) {
        writeError(out);
        out.print("'", name, "' is read-only");
        out.newline();
        return Status::ReadOnly;
    }
    return printBinding(out, name, print);
}

void copyText(std::span<char> field, std::string_view text) noexcept {
    const std::size_t count = std::min(text.size(), field.size() - 1U);
    static_cast<void>(std::copy_n(text.begin(), count, field.begin()));
    field[count] = '\0';
}

bool textFits(std::optional<std::string_view> value, std::size_t capacity) noexcept {
    return value.has_value() && (value->size() < capacity);
}

Status dispatchLine(const Node& root, std::string_view line, std::span<Token> tokens, std::span<std::string_view> words,
                    std::span<char> scratch, OutputWriter& out, void* context) noexcept {
    std::size_t count{0U};
    const TokenizeError error = tokenizeLine(line, tokens, count);
    if (error == TokenizeError::UnterminatedQuote) {
        return reportLineError(out, "unterminated quote");
    }
    if (error == TokenizeError::TooManyTokens) {
        return reportLineError(out, "too many words");
    }
    std::size_t used{0U};
    for (std::size_t i{0U}; i < count; ++i) {
        const std::optional<std::string_view> text = unescapeToken(tokens[i], scratch.subspan(used));
        if (!text.has_value()) {
            return reportLineError(out, "line too long");
        }
        words[i] = *text;
        used += tokens[i].escaped ? text->size() : 0U;
    }
    return dispatchWords(root, words.first(count), out, context);
}

void completeWords(const Node& root, Words words, std::string_view prefix, CompletionSink emit) noexcept {
    const bool helping = !words.empty() && (words.front() == kHelpWord);
    const Words path = helping ? words.subspan(1U) : words;
    const Lookup found = lookup(root, path);
    if (!found.matched) {
        return;
    }
    if (isGroup(found.node)) {
        if (!helping && path.empty()) {
            emitIfPrefix(kHelpWord, prefix, true, emit);
        }
        const std::size_t count = found.node.ops->count(found.node.self);
        for (std::size_t i{0U}; i < count; ++i) {
            emitIfPrefix(found.node.ops->child(found.node.self, i).name, prefix, true, emit);
        }
        return;
    }
    const std::size_t count = found.node.ops->count(found.node.self);
    const std::size_t index = path.size() - found.depth;
    if (helping || (count == 0U)) {
        return;
    }
    const ArgView arg = found.node.ops->arg(found.node.self, std::min(index, count - 1U));
    if ((index < count) || (arg.kind == ArgKind::Variadic)) {
        arg.complete(arg.self, prefix, emit);
    }
}

}  // namespace ConsoleCore::detail
