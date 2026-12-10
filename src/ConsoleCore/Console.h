#ifndef CONSOLECORE_CONSOLE_H
#define CONSOLECORE_CONSOLE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>

#include "Command.h"
#include "CommandLine.h"
#include "Config.h"
#include "History.h"
#include "LineEditor.h"
#include "Output.h"

namespace ConsoleCore {

namespace detail {

// One registered top-level entry: the command object, a trampoline that recovers
// its tree Node, and the dispatch context (nullptr for stateless entries). Three
// pointers: 12 bytes on a 32-bit target, so maxCommands slots stay affordable.
struct ConsoleEntry {
    const void* self{nullptr};
    Node (*nodeOf)(const void*) noexcept {nullptr};
    void* context{nullptr};
};

// Sink used while no IOutput is attached, so EditParams.out is never null.
struct NullOutput final : IOutput {
    void write(std::string_view /*data*/) noexcept override;
};

// Type-erased view of a History<Cfg> for the built-in `history` command; every
// pointer is null when the config has no history.
struct HistoryAccess {
    void* self{nullptr};
    void (*forEach)(const void*, std::span<char>, FunctionRef<void(std::size_t, std::string_view)>) noexcept {nullptr};
    void (*clear)(void*) noexcept {nullptr};
};

// The console runtime core lives in Console.cpp: every decision is made there, so
// each branch is scored once instead of once per template instantiation.
[[nodiscard]] std::uint8_t consolePromptLen(std::string_view prompt) noexcept;
void consolePrintPrompt(IOutput* out, std::string_view prompt, bool color) noexcept;
[[nodiscard]] bool consoleAdd(std::span<ConsoleEntry> entries, std::uint8_t& count, const ConsoleEntry& entry,
                              const ConsoleConfig& cfg) noexcept;
// Two entry points, chosen by `if constexpr` on Cfg.enableQuotedArgs: a Minimal
// build never references the quote/escape tokenizer, so it is dead-stripped.
[[nodiscard]] Status consoleExecuteQuoted(std::span<const ConsoleEntry> entries, std::string_view line,
                                          std::span<Token> tokens, std::span<std::string_view> words,
                                          std::span<char> scratch, const HistoryAccess& history,
                                          const ConsoleConfig& cfg, IOutput* out) noexcept;
[[nodiscard]] Status consoleExecutePlain(std::span<const ConsoleEntry> entries, std::string_view line,
                                         std::span<std::string_view> words, std::span<char> scratch,
                                         const HistoryAccess& history, const ConsoleConfig& cfg, IOutput* out) noexcept;
void consoleEnumerate(std::span<const ConsoleEntry> entries, Words completed, std::string_view prefix,
                      CompletionSink emit, const ConsoleConfig& cfg) noexcept;

// Node trampoline for one registered entry type (Command, CommandGroup,
// CommandTable and Binding all expose a const node()).
template <typename T>
[[nodiscard]] Node consoleNodeOf(const void* self) noexcept {
    return static_cast<const T*>(self)->node();
}

template <typename H>
void consoleForEachHistory(const void* self, std::span<char> scratch,
                           FunctionRef<void(std::size_t, std::string_view)> emit) noexcept {
    static_cast<const H*>(self)->forEach(scratch, emit);
}

template <typename H>
void consoleClearHistory(void* self) noexcept {
    static_cast<H*>(self)->clear();
}

}  // namespace detail

// The interactive console: a transport-attached line editor over a registered
// command tree, with the built-in `help` and `history` commands. Everything the
// config turns off is compiled out: Console<MinimalConfig> keeps no history ring,
// no editor state and no colour frame.
template <ConsoleConfig Cfg = FullConfig>
class Console {
public:
    // Self-validating: Console<badConfig> is a compile error, never a surprise.
    static constexpr ConsoleConfig kConfig = validateConfig(Cfg);

    // The prompt text must outlive the console (a literal or a static buffer):
    // only a pointer and a length clamped to 255 bytes are stored.
    explicit Console(std::string_view text = "> ") noexcept
        : promptData_{text.data()}, promptLen_{detail::consolePromptLen(text)} {}

    void attach(IInput& input, IOutput& output) noexcept {
        input_ = &input;
        output_ = &output;
    }
    void setInput(IInput& input) noexcept { input_ = &input; }
    void setOutput(IOutput& output) noexcept { output_ = &output; }
    void setPrompt(std::string_view text) noexcept {
        promptData_ = text.data();
        promptLen_ = detail::consolePromptLen(text);
    }

    [[nodiscard]] std::string_view prompt() const noexcept { return std::string_view{promptData_, promptLen_}; }
    [[nodiscard]] std::size_t entryCount() const noexcept { return entryCount_; }
    [[nodiscard]] LineEditor<Cfg>& editor() noexcept { return editor_; }

    [[nodiscard]] History<Cfg>& history() noexcept
        requires(Cfg.enableHistory)
    {
        return history_;
    }

    // Writes the prompt inside a colour frame (no-op while no output is attached).
    void printPrompt() noexcept { detail::consolePrintPrompt(output_, prompt(), Cfg.enableAnsiColor); }

    // Registers one entry for its whole lifetime: the object must outlive the
    // console, so an rvalue argument is a compile error. Returns false when the
    // entry table is full, or when a top-level name collides with a registered
    // entry or with a built-in this config enables.
    template <typename... Es>
    bool add(const CommandTable<Es...>& table) noexcept {
        return addStateless(table);
    }
    template <typename... Es>
    bool add(const CommandGroup<Es...>& group) noexcept {
        return addStateless(group);
    }
    template <typename H, typename... Vs>
    bool add(const Command<H, Vs...>& cmd) noexcept {
        return addStateless(cmd);
    }
    template <typename F, typename V, typename OC, bool RO>
    bool add(const Binding<F, V, OC, RO>& binding) noexcept {
        return addStateless(binding);
    }

    template <typename... Es, typename Context>
    bool add(const CommandTable<Es...>& table, Context& context) noexcept {
        return addContextual(table, context);
    }
    template <typename... Es, typename Context>
    bool add(const CommandGroup<Es...>& group, Context& context) noexcept {
        return addContextual(group, context);
    }
    template <typename H, typename... Vs, typename Context>
    bool add(const Command<H, Vs...>& cmd, Context& context) noexcept {
        return addContextual(cmd, context);
    }
    template <typename F, typename V, typename OC, bool RO, typename Context>
    bool add(const Binding<F, V, OC, RO>& binding, Context& context) noexcept {
        return addContextual(binding, context);
    }

    template <typename... Es>
    bool add(CommandTable<Es...>&& entry) = delete;
    template <typename... Es, typename Context>
    bool add(CommandTable<Es...>&& entry, Context& context) = delete;
    template <typename... Es>
    bool add(CommandGroup<Es...>&& entry) = delete;
    template <typename... Es, typename Context>
    bool add(CommandGroup<Es...>&& entry, Context& context) = delete;
    template <typename H, typename... Vs>
    bool add(Command<H, Vs...>&& entry) = delete;
    template <typename H, typename... Vs, typename Context>
    bool add(Command<H, Vs...>&& entry, Context& context) = delete;
    template <typename F, typename V, typename OC, bool RO>
    bool add(Binding<F, V, OC, RO>&& entry) = delete;
    template <typename F, typename V, typename OC, bool RO, typename Context>
    bool add(Binding<F, V, OC, RO>&& entry, Context& context) = delete;

    // Runs one line as if it had been typed: tokenizes it, applies a built-in or
    // dispatches it, and reports every error on the attached output.
    [[nodiscard]] Status execute(std::string_view line) noexcept {
        std::array<std::string_view, Cfg.maxTokens> words{};
        if constexpr (Cfg.enableQuotedArgs) {
            std::array<Token, Cfg.maxTokens> tokens{};
            std::array<char, Cfg.maxLineLength> scratch{};
            return detail::consoleExecuteQuoted(topEntries(), line, tokens, words, scratch, historyAccess(), kConfig,
                                                output_);
        } else if constexpr (Cfg.enableHistory) {
            // The built-in `history` command decodes its entries into this scratch, so the
            // plain path needs one too; without history the plain path never allocates any.
            std::array<char, Cfg.maxLineLength> scratch{};
            return detail::consoleExecutePlain(topEntries(), line, words, scratch, historyAccess(), kConfig, output_);
        } else {
            return detail::consoleExecutePlain(topEntries(), line, words, {}, historyAccess(), kConfig, output_);
        }
    }

    // Feeds one received byte to the line editor; a completed line goes to history
    // and is dispatched. Safe while no output is attached.
    void feed(std::uint8_t byte) noexcept {
        detail::NullOutput fallback;
        IOutput* sink = output_;
        if (sink == nullptr) {
            sink = &fallback;
        }
        if constexpr (Cfg.enableLineEditing) {
            std::array<std::string_view, Cfg.maxTokens> wordScratch{};
            std::array<char, Cfg.maxLineLength> charScratch{};
            LineEvent event{LineEvent::None};
            if constexpr (Cfg.enableTabComplete) {
                const auto enumerate = [this](detail::Words done, std::string_view prefix,
                                              CompletionSink emit) noexcept {
                    detail::consoleEnumerate(topEntries(), done, prefix, emit, kConfig);
                };
                const CompleteHooks complete{CompleteEnumerateFn{enumerate}};
                event = feedEdited(*sink, byte, wordScratch, charScratch, &complete);
            } else {
                event = feedEdited(*sink, byte, wordScratch, charScratch, nullptr);
            }
            handleEvent(event);
        } else {
            handleEvent(feedPlain(*sink, byte));
        }
    }

    void feed(std::span<const std::uint8_t> bytes) noexcept {
        for (const std::uint8_t byte : bytes) {
            feed(byte);
        }
    }

    // Reads and feeds at most Cfg.maxBytesPerPoll bytes: the watchdog-safe poll()
    // of a loop(). Returns the number of bytes read.
    std::size_t poll() noexcept {
        if (input_ == nullptr) {
            return 0U;
        }
        std::size_t read{0U};
        while (read < Cfg.maxBytesPerPoll) {
            const std::int16_t byte = input_->readByte();
            if (byte < 0) {
                break;
            }
            feed(static_cast<std::uint8_t>(byte));
            ++read;
        }
        return read;
    }

private:
    [[nodiscard]] std::span<const detail::ConsoleEntry> topEntries() const noexcept {
        return std::span<const detail::ConsoleEntry>{entries_}.first(entryCount_);
    }

    [[nodiscard]] detail::HistoryAccess historyAccess() noexcept {
        if constexpr (Cfg.enableHistory) {
            return detail::HistoryAccess{&history_, &detail::consoleForEachHistory<History<Cfg>>,
                                         &detail::consoleClearHistory<History<Cfg>>};
        } else {
            return detail::HistoryAccess{};
        }
    }

    template <typename T>
    [[nodiscard]] bool addStateless(const T& entry) noexcept {
        static_assert(std::is_void_v<typename T::ContextType>,
                      "Console::add: this entry has a member handler or binding; add(entry, context)");
        return addEntry(entry, nullptr);
    }

    template <typename T, typename Context>
    [[nodiscard]] bool addContextual(const T& entry, Context& context) noexcept {
        static_assert(!std::is_void_v<typename T::ContextType>,
                      "Console::add: no member handler or binding of this entry needs a context");
        static_assert(
            std::is_convertible_v<Context*, typename T::ContextType*>,
            "Console::add: the context must be a non-const object of (a class derived from) the handlers' class");
        typename T::ContextType& target = context;  // derived-to-base adjustment before type erasure
        return addEntry(entry, static_cast<void*>(std::addressof(target)));
    }

    template <typename T>
    [[nodiscard]] bool addEntry(const T& entry, void* context) noexcept {
        const detail::ConsoleEntry slot{std::addressof(entry), &detail::consoleNodeOf<T>, context};
        return detail::consoleAdd(std::span<detail::ConsoleEntry>{entries_}, entryCount_, slot, kConfig);
    }

    // Builds the editor parameters and feeds one byte. The hook objects live in
    // the caller's frame, which spans this call.
    [[nodiscard]] LineEvent feedRun(IOutput& sink, std::uint8_t byte, std::span<std::string_view> wordScratch,
                                    std::span<char> charScratch, const HistoryHooks* historyHooks,
                                    const CompleteHooks* complete) noexcept {
        EditParams params{};
        params.out = &sink;
        params.history = historyHooks;
        params.complete = complete;
        params.wordScratch = wordScratch;
        params.charScratch = charScratch;
        params.prompt = prompt();
        return editor_.feed(byte, params);
    }

    [[nodiscard]] LineEvent feedEdited(IOutput& sink, std::uint8_t byte, std::span<std::string_view> wordScratch,
                                       std::span<char> charScratch, const CompleteHooks* complete) noexcept {
        if constexpr (Cfg.enableHistory) {
            // cppcheck analyses these lambdas against History<Cfg, false> too, whose
            // navigations return false by definition (if constexpr drops that one).
            const auto up = [this](std::string_view current, std::span<char> buffer, std::size_t& length) noexcept {
                // cppcheck-suppress knownConditionTrueFalse
                return history_.navigateUp(current, buffer, length);
            };
            const auto down = [this](std::span<char> buffer, std::size_t& length) noexcept {
                // cppcheck-suppress knownConditionTrueFalse
                return history_.navigateDown(buffer, length);
            };
            const auto leave = [this]() noexcept { history_.detach(); };
            const HistoryHooks hooks{
                .navigateUp = HistoryUpFn{up}, .navigateDown = HistoryDownFn{down}, .detach = HistoryDetachFn{leave}};
            return feedRun(sink, byte, wordScratch, charScratch, &hooks, complete);
        } else {
            return feedRun(sink, byte, wordScratch, charScratch, nullptr, complete);
        }
    }

    [[nodiscard]] LineEvent feedPlain(IOutput& sink, std::uint8_t byte) noexcept {
        EditParams params{};
        params.out = &sink;
        params.prompt = prompt();
        return editor_.feed(byte, params);
    }

    void handleEvent(LineEvent event) noexcept {
        if (event == LineEvent::Submit) {
            const std::string_view line = editor_.line();
            if constexpr (Cfg.enableHistory) {
                static_cast<void>(history_.push(line));
            }
            editor_.clear();
            static_cast<void>(execute(line));
            printPrompt();
        } else if constexpr (Cfg.enableLineEditing) {
            if (event == LineEvent::Cancelled) {
                printPrompt();
            }
        }
    }

    IInput* input_{nullptr};
    IOutput* output_{nullptr};
    const char* promptData_{nullptr};
    std::array<detail::ConsoleEntry, Cfg.maxCommands> entries_{};
    [[no_unique_address]] History<Cfg> history_{};
    LineEditor<Cfg> editor_{};
    std::uint8_t promptLen_{0U};
    std::uint8_t entryCount_{0U};
};

// The 32-bit RAM budgets (4-byte pointers); the ESP32 probes enforce them absolutely.
static_assert((sizeof(void*) != 4U) || (sizeof(Console<MinimalConfig>) <= 256U));
static_assert((sizeof(void*) != 4U) || (sizeof(Console<FullConfig>) <= 1024U));

}  // namespace ConsoleCore

#endif  // CONSOLECORE_CONSOLE_H
