#ifndef CONSOLECORE_COMMAND_H
#define CONSOLECORE_COMMAND_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "CommandLine.h"
#include "Config.h"
#include "Enum.h"
#include "Output.h"
#include "Types.h"
#include "Validators.h"

namespace ConsoleCore {

enum class Status : std::uint8_t { Ok, Error, InvalidArgs, NotFound, ReadOnly };

namespace detail {

// Declared, never defined, never constexpr: see Config.h.
void args_error_duplicate_name() noexcept;
void group_error_duplicate_subcommand() noexcept;
void commandset_error_duplicate_command() noexcept;
void commandset_error_reserved_help() noexcept;
void bind_error_string_does_not_fit_field() noexcept;
void bind_error_null_field() noexcept;
void args_error_optional_before_required_variadic() noexcept;

using Words = std::span<const std::string_view>;

// Type-erased argument descriptor: what the generic (non-template) dispatcher,
// help and completion code needs to know about one validator.
struct ArgView {
    std::string_view name;
    ArgKind kind{ArgKind::Required};
    std::size_t minCount{1U};
    std::size_t maxCount{1U};
    const void* self{nullptr};
    void (*writeHint)(const void*, OutputWriter&) noexcept {nullptr};
    void (*complete)(const void*, std::string_view, CompletionSink) noexcept {nullptr};
};

struct NodeOps;

// One command-tree entry. Groups have child(); leaves (Cmd, Bind) have run() and arg().
// count() is the number of children (group) or of arguments (leaf).
struct Node {
    std::string_view name;
    std::string_view help;
    const void* self{nullptr};
    const NodeOps* ops{nullptr};
};

using ArgOp = ArgView (*)(const void*, std::size_t) noexcept;

struct NodeOps {
    Status (*run)(const void*, Words, OutputWriter&, void*) noexcept;
    std::size_t (*count)(const void*) noexcept;
    Node (*child)(const void*, std::size_t) noexcept;
    ArgOp arg;
};

template <typename V>
void writeHintOf(const void* self, OutputWriter& out) noexcept {
    static_cast<const V*>(self)->writeHint(out);
}

template <typename V>
void completeOf(const void* self, std::string_view prefix, CompletionSink emit) noexcept {
    completeWith(*static_cast<const V*>(self), prefix, emit);
}

template <typename V>
[[nodiscard]] ArgView argViewOf(const V& validator, ArgKind kind) noexcept {
    ArgView view{.name = validator.name(),
                 .kind = kind,
                 .minCount = 1U,
                 .maxCount = 1U,
                 .self = &validator,
                 .writeHint = &writeHintOf<V>,
                 .complete = &completeOf<V>};
    if constexpr (V::kKind == ArgKind::Variadic) {
        view.minCount = validator.minimum();
        view.maxCount = validator.maximum();
    }
    return view;
}

template <typename V>
[[nodiscard]] std::optional<typename V::ValueType> takeArg(const V& validator, Words words,
                                                           std::size_t index) noexcept {
    if constexpr (V::kKind == ArgKind::Required) {
        return validator.parse(words[index]);
    } else {
        return validator.take(words, index);
    }
}

using StatusFn = FunctionRef<Status()>;
using VoidFn = FunctionRef<void()>;
using TextFn = FunctionRef<bool(std::string_view)>;

// Runtime core (Command.cpp). Every decision of a command run lives here, not in
// the per-type templates, which only parse, store and call. Errors are written
// to out as one line.
// Arity check, then next().
[[nodiscard]] Status runChecked(std::span<const ArgView> args, Words words, OutputWriter& out, StatusFn next) noexcept;
// Reports the first argument whose parse failed, else invoke().
[[nodiscard]] Status callIfParsed(std::span<const bool> parsed, Words words, std::span<const ArgView> args,
                                  OutputWriter& out, StatusFn invoke) noexcept;
// Rejects a missing dispatch context, else invoke().
[[nodiscard]] Status callWithContext(const void* context, OutputWriter& out, std::string_view name,
                                     StatusFn invoke) noexcept;
// The typed steps of a binding: parse(text) validates, commit() stores, print() writes the value.
struct BindingSteps {
    TextFn parse;
    VoidFn commit;
    VoidFn print;
};

// Binding get / validated set.
[[nodiscard]] Status runBinding(std::span<const ArgView> args, Words words, OutputWriter& out, std::string_view name,
                                const BindingSteps& steps) noexcept;
[[nodiscard]] Status runReadOnly(Words words, OutputWriter& out, std::string_view name, VoidFn print) noexcept;
void copyText(std::span<char> field, std::string_view text) noexcept;

// True when a parsed text view fits strictly inside a char[capacity] field (it needs
// room for the NUL). Guards a Custom<...> bound to a char array, whose parse() has no
// maxLen() for Bind() to check at compile time; Str(...).len() keeps its compile-time check.
[[nodiscard]] bool textFits(std::optional<std::string_view> value, std::size_t capacity) noexcept;
[[nodiscard]] Status dispatchLine(const Node& root, std::string_view line, std::span<Token> tokens,
                                  std::span<std::string_view> words, std::span<char> scratch, OutputWriter& out,
                                  void* context) noexcept;
void completeWords(const Node& root, Words words, std::string_view prefix, CompletionSink emit) noexcept;

// Command-tree primitives shared with Console.cpp (its help, dispatch and name
// lookup need exactly what CommandTable's own dispatch uses).
[[nodiscard]] bool isGroup(const Node& node) noexcept;
[[nodiscard]] std::optional<Node> findChild(const Node& group, std::string_view name) noexcept;
void writeError(OutputWriter& out) noexcept;
void writeChildren(OutputWriter& out, const Node& group) noexcept;
void writeArgUsage(OutputWriter& out, const ArgView& arg) noexcept;
[[nodiscard]] Status reportUnknown(OutputWriter& out, std::string_view word) noexcept;
[[nodiscard]] Status reportNeedsSubcommand(OutputWriter& out, const Node& group) noexcept;
[[nodiscard]] Status reportLineError(OutputWriter& out, std::string_view message) noexcept;
void writeGroupHelp(const Node& group, OutputWriter& out) noexcept;
void writeLeafUsage(const Node& leaf, Words path, OutputWriter& out) noexcept;
[[nodiscard]] Status dispatchWords(const Node& root, Words words, OutputWriter& out, void* context) noexcept;

enum class ArgOrder : std::uint8_t { Ok, OptionalBeforeRequired, VariadicNotLast };

[[nodiscard]] consteval ArgOrder checkArgOrder(std::span<const ArgKind> kinds) noexcept {
    bool seenOptional = false;
    for (std::size_t i{0U}; i < kinds.size(); ++i) {
        if ((kinds[i] == ArgKind::Variadic) && ((i + 1U) != kinds.size())) {
            return ArgOrder::VariadicNotLast;
        }
        if ((kinds[i] == ArgKind::Required) && seenOptional) {
            return ArgOrder::OptionalBeforeRequired;
        }
        seenOptional = seenOptional || (kinds[i] == ArgKind::Optional);
    }
    return ArgOrder::Ok;
}

[[nodiscard]] consteval bool hasDuplicateName(std::span<const std::string_view> names) noexcept {
    for (std::size_t i{0U}; i < names.size(); ++i) {
        for (std::size_t j{0U}; j < i; ++j) {
            if (names[i] == names[j]) {
                return true;
            }
        }
    }
    return false;
}

template <typename... Ts>
struct TypeList {};

// The minimum count of a Variadic argument, 0 for every other validator.
template <typename V>
[[nodiscard]] consteval std::size_t variadicMinimum(const V& validator) noexcept {
    if constexpr (V::kKind == ArgKind::Variadic) {
        return validator.minimum();
    } else {
        return 0U;
    }
}

// The class member handlers and bindings of a table run on: void when every
// entry is stateless, else the one class they all share.
template <typename A, typename B>
struct MergeContext {
    static_assert(std::is_void_v<A> || std::is_void_v<B> || std::is_same_v<A, B>,
                  "Group/CommandSet: all member handlers and bindings must use one context class");
    using type = std::conditional_t<std::is_void_v<A>, B, A>;
};

template <typename... Ts>
struct CommonContext {
    using type = void;
};

template <typename T, typename... Ts>
struct CommonContext<T, Ts...> {
    using type = typename MergeContext<T, typename CommonContext<Ts...>::type>::type;
};

// Return type, parameter list and (for member functions) class of a handler.
template <typename F>
struct CallableTraits : CallableTraits<decltype(&F::operator())> {};

template <typename R, typename... P>
struct CallableTraits<R (*)(P...)> {
    using Return = R;
    using Params = TypeList<P...>;
    using Object = void;
};

template <typename R, typename... P>
struct CallableTraits<R (*)(P...) noexcept> : CallableTraits<R (*)(P...)> {};

template <typename R, typename C, typename... P>
struct CallableTraits<R (C::*)(P...)> {
    using Return = R;
    using Params = TypeList<P...>;
    using Object = C;
};

template <typename R, typename C, typename... P>
struct CallableTraits<R (C::*)(P...) noexcept> : CallableTraits<R (C::*)(P...)> {};

template <typename R, typename C, typename... P>
struct CallableTraits<R (C::*)(P...) const> {
    using Return = R;
    using Params = TypeList<P...>;
    using Object = const C;
};

template <typename R, typename C, typename... P>
struct CallableTraits<R (C::*)(P...) const noexcept> : CallableTraits<R (C::*)(P...) const> {};

template <typename List>
struct SplitWriter {
    static constexpr bool kTakesWriter = false;
    using Values = List;
};

template <typename... P>
struct SplitWriter<TypeList<OutputWriter&, P...>> {
    static constexpr bool kTakesWriter = true;
    using Values = TypeList<P...>;
};

template <typename... P, typename... Vs>
[[nodiscard]] consteval bool sameArity(TypeList<P...> /*params*/, TypeList<Vs...> /*validators*/) noexcept {
    return sizeof...(P) == sizeof...(Vs);
}

template <typename... P, typename... Vs>
[[nodiscard]] consteval bool sameTypes(TypeList<P...> /*params*/, TypeList<Vs...> /*validators*/) noexcept {
    if constexpr (sizeof...(P) != sizeof...(Vs)) {
        return false;
    } else {
        return (std::is_same_v<std::remove_cvref_t<P>, typename Vs::ValueType> && ...);
    }
}

template <typename T>
struct IsFixedBytes : std::false_type {};

template <std::size_t N>
struct IsFixedBytes<FixedBytes<N>> : std::true_type {};

template <typename T>
void writeFieldValue(OutputWriter& out, const T& value) noexcept {
    if constexpr (std::is_enum_v<T>) {
        out.write(enumToString(value));
    } else if constexpr (IsFixedBytes<T>::value) {
        out.writeHexBytes(value.span());
    } else {
        out << value;
    }
}

template <typename Field>
struct FieldTraits;

template <typename T>
struct FieldTraits<T*> {
    using Object = void;
    using Value = T;
};

template <typename T, typename C>
struct FieldTraits<T C::*> {
    using Object = C;
    using Value = T;
};

struct NoChange {};

// The entries of a Group or CommandSet; its Node is the group node itself.
template <typename... Entries>
class EntryList {
public:
    static_assert(sizeof...(Entries) > 0U, "Group/CommandSet: needs at least one entry");
    static constexpr std::size_t kSize{sizeof...(Entries)};

    using ContextType = typename CommonContext<typename Entries::ContextType...>::type;

    constexpr explicit EntryList(Entries... entries) noexcept : entries_{entries...} {}

    [[nodiscard]] constexpr std::array<std::string_view, kSize> names() const noexcept {
        return std::apply([](const Entries&... entry) { return std::array<std::string_view, kSize>{entry.name()...}; },
                          entries_);
    }

    [[nodiscard]] Node node(std::string_view name, std::string_view help) const noexcept {
        return Node{.name = name, .help = help, .self = this, .ops = &kOps};
    }

private:
    static std::size_t countOf(const void* /*self*/) noexcept { return kSize; }

    static Node childOf(const void* self, std::size_t index) noexcept {
        const std::array<Node, kSize> nodes =
            std::apply([](const Entries&... entry) { return std::array<Node, kSize>{entry.node()...}; },
                       static_cast<const EntryList*>(self)->entries_);
        return std::span<const Node>{nodes}[index];
    }

    static constexpr NodeOps kOps{.run = nullptr, .count = &countOf, .child = &childOf, .arg = nullptr};

    std::tuple<Entries...> entries_;
};

}  // namespace detail

template <typename... Vs>
class ArgSet {
public:
    [[nodiscard]] constexpr const std::tuple<Vs...>& validators() const noexcept { return validators_; }

private:
    // Only Args(), which checks order and names, may build one (review #806).
    template <typename... Us>
    friend consteval ArgSet<Us...> Args(Us... validators) noexcept;

    constexpr explicit ArgSet(Vs... validators) noexcept : validators_{validators...} {}

    std::tuple<Vs...> validators_;
};

// Args(validators...): checks order (Opt after required, Variadic last) and unique names.
template <typename... Vs>
[[nodiscard]] consteval ArgSet<Vs...> Args(Vs... validators) noexcept {
    constexpr std::array<ArgKind, sizeof...(Vs)> kKinds{Vs::kKind...};
    static_assert(detail::checkArgOrder(kKinds) != detail::ArgOrder::VariadicNotLast,
                  "Args: Variadic(...) must be the last argument");
    static_assert(detail::checkArgOrder(kKinds) != detail::ArgOrder::OptionalBeforeRequired,
                  "Args: Opt(...) cannot precede a required argument");
    const std::array<std::string_view, sizeof...(Vs)> names{validators.name()...};
    if (detail::hasDuplicateName(names)) {
        detail::args_error_duplicate_name();
    }
    // An omitted Opt(...) before a Variadic that needs values would hand them to the Opt.
    constexpr bool kHasOptional = ((Vs::kKind == ArgKind::Optional) || ...);
    const std::array<std::size_t, sizeof...(Vs)> minima{detail::variadicMinimum(validators)...};
    for (const std::size_t minimum : minima) {
        if (kHasOptional && (minimum > 0U)) {
            detail::args_error_optional_before_required_variadic();
        }
    }
    return ArgSet<Vs...>{validators...};
}

// A leaf command: parses every argument with its validator, then calls the
// handler with exactly the validators' ValueTypes. Handler forms:
//   Status(OutputWriter&, T...)  void(OutputWriter&, T...)  Status(T...)  void(T...)
// as a lambda, function pointer or member function pointer (called on the
// dispatch context object).
template <typename Handler, typename... Vs>
class Command {
    using Traits = detail::CallableTraits<Handler>;
    using Return = typename Traits::Return;
    using Split = detail::SplitWriter<typename Traits::Params>;
    static constexpr bool kIsMember = std::is_member_function_pointer_v<Handler>;
    static constexpr std::size_t kArgCount{sizeof...(Vs)};

    static_assert(std::is_same_v<Return, Status> || std::is_void_v<Return>,
                  "Cmd: the handler must return Status or void");
    static_assert(detail::sameArity(typename Split::Values{}, detail::TypeList<Vs...>{}),
                  "Cmd: handler arity must match Args(...)");
    static_assert(detail::sameTypes(typename Split::Values{}, detail::TypeList<Vs...>{}),
                  "Cmd: handler parameter types must exactly match the validators' ValueTypes");

public:
    // The class a member-function handler runs on (void for free callables).
    using ContextType = std::conditional_t<kIsMember, std::remove_const_t<typename Traits::Object>, void>;

    constexpr Command(const Name& name, std::string_view help, ArgSet<Vs...> args, Handler handler) noexcept
        : name_{name.text()}, help_{help}, args_{args.validators()}, handler_{handler} {}

    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

    [[nodiscard]] detail::Node node() const noexcept {
        return detail::Node{.name = name_, .help = help_, .self = this, .ops = &kOps};
    }

    // Runs the command on its argument words (the words after the command name).
    [[nodiscard]] Status run(detail::Words words, OutputWriter& out, void* context = nullptr) const noexcept {
        const std::array<detail::ArgView, kArgCount> views = argViews();
        const auto next = [&]() noexcept {
            return parseAndCall(std::index_sequence_for<Vs...>{}, views, words, out, context);
        };
        return detail::runChecked(views, words, out, detail::StatusFn{next});
    }

private:
    [[nodiscard]] std::array<detail::ArgView, kArgCount> argViews() const noexcept {
        return std::apply(
            [](const Vs&... validator) {
                return std::array<detail::ArgView, kArgCount>{detail::argViewOf(validator, Vs::kKind)...};
            },
            args_);
    }

    template <std::size_t... I>
    [[nodiscard]] Status parseAndCall(std::index_sequence<I...> /*indices*/, std::span<const detail::ArgView> views,
                                      detail::Words words, OutputWriter& out, void* context) const noexcept {
        [[maybe_unused]] std::tuple<std::optional<typename Vs::ValueType>...> parsed{
            detail::takeArg(std::get<I>(args_), words, I)...};
        const std::array<bool, kArgCount> ok{std::get<I>(parsed).has_value()...};
        const auto invoke = [&]() noexcept { return call(out, context, *std::get<I>(parsed)...); };
        return detail::callIfParsed(ok, words, views, out, detail::StatusFn{invoke});
    }

    template <typename... Values>
    [[nodiscard]] Status call(OutputWriter& out, void* context, Values&... values) const noexcept {
        if constexpr (kIsMember) {
            const auto invoke = [&]() noexcept {
                auto& object = *static_cast<typename Traits::Object*>(context);
                return finish(std::tuple_cat(std::tie(object), writerArg(out), std::tie(values...)));
            };
            return detail::callWithContext(context, out, name_, detail::StatusFn{invoke});
        } else {
            return finish(std::tuple_cat(writerArg(out), std::tie(values...)));
        }
    }

    [[nodiscard]] static auto writerArg(OutputWriter& out) noexcept {
        if constexpr (Split::kTakesWriter) {
            return std::tie(out);
        } else {
            return std::tuple<>{};
        }
    }

    // std::apply performs the call (member pointers included); void handlers report Ok.
    template <typename Tuple>
    [[nodiscard]] Status finish(const Tuple& arguments) const noexcept {
        if constexpr (std::is_void_v<Return>) {
            std::apply(handler_, arguments);
            return Status::Ok;
        } else {
            return std::apply(handler_, arguments);
        }
    }

    static Status runOf(const void* self, detail::Words words, OutputWriter& out, void* context) noexcept {
        return static_cast<const Command*>(self)->run(words, out, context);
    }

    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    static std::size_t countOf(const void* /*self*/) noexcept { return kArgCount; }

    static detail::ArgView argOf(const void* self, std::size_t index) noexcept {
        const std::array<detail::ArgView, kArgCount> views = static_cast<const Command*>(self)->argViews();
        return std::span<const detail::ArgView>{views}[index];
    }

    // No argument accessor for a command without arguments (count() is 0, it is never asked).
    [[nodiscard]] static consteval detail::ArgOp argOp() noexcept {
        if constexpr (kArgCount == 0U) {
            return nullptr;
        } else {
            return &argOf;
        }
    }

    static constexpr detail::NodeOps kOps{.run = &runOf, .count = &countOf, .child = nullptr, .arg = argOp()};

    std::string_view name_;
    std::string_view help_;
    std::tuple<Vs...> args_;
    Handler handler_;
};

template <typename Handler, typename... Vs>
[[nodiscard]] constexpr Command<Handler, Vs...> Cmd(const Name& name, std::string_view help, ArgSet<Vs...> args,
                                                    Handler handler) noexcept {
    return Command<Handler, Vs...>{name, help, args, handler};
}

// A config property: 0 args prints "<name> = <value>", 1 arg validates and sets
// the field (then calls onChange and prints it). Field: T* or T Class::* (the
// latter resolved on the dispatch context object); char[N] fields take Str(...).
// ReadOnly bindings only print: set attempts fail with Status::ReadOnly.
template <typename Field, typename V, typename OnChange, bool ReadOnly = false>
class Binding {
    using FieldInfo = detail::FieldTraits<Field>;
    using Object = typename FieldInfo::Object;
    using Value = typename FieldInfo::Value;
    using ValueType = typename V::ValueType;
    static constexpr bool kIsText = std::is_array_v<Value>;

    static_assert(V::kKind == ArgKind::Required, "Bind: the validator must be a single-token validator");
    static_assert(!std::is_same_v<Value, std::string_view>, "Bind: bind Str(...) to a char[N] field");
    static_assert(kIsText ? (std::is_same_v<std::remove_extent_t<Value>, char> &&
                             std::is_same_v<ValueType, std::string_view>)
                          : std::is_same_v<Value, ValueType>,
                  "Bind: field type must exactly match the validator's ValueType");

public:
    using ContextType = Object;  // void for a T* field

    template <typename F>
    [[nodiscard]] consteval Binding<Field, V, F, ReadOnly> onChange(F callback) const noexcept {
        static_assert(std::is_invocable_v<const F&, const ValueType&>, "Bind: onChange must accept the value");
        return Binding<Field, V, F, ReadOnly>{*this, callback};
    }

    [[nodiscard]] consteval Binding<Field, V, OnChange, true> readOnly() const noexcept {
        return Binding<Field, V, OnChange, true>{*this, onChange_};
    }

    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

    [[nodiscard]] detail::Node node() const noexcept {
        return detail::Node{.name = name_, .help = help_, .self = this, .ops = &kOps};
    }

    [[nodiscard]] Status run(detail::Words words, OutputWriter& out, void* context = nullptr) const noexcept {
        if constexpr (std::is_void_v<Object>) {
            return access(*field_, words, out);
        } else {
            const auto invoke = [&]() noexcept { return access(static_cast<Object*>(context)->*field_, words, out); };
            return detail::callWithContext(context, out, name_, detail::StatusFn{invoke});
        }
    }

private:
    template <typename F2, typename V2, typename C2, bool R2>
    friend class Binding;

    // Only Bind(), which checks the field pointer and the string capacity, may build one (review #806).
    template <typename F2, typename V2>
    friend consteval Binding<F2, V2, detail::NoChange> Bind(const Name& name, std::string_view help, F2 field,
                                                            V2 validator) noexcept;

    constexpr Binding(const Name& name, std::string_view help, Field field, V validator, OnChange change) noexcept
        : name_{name.text()}, help_{help}, field_{field}, validator_{validator}, onChange_{change} {}

    template <typename Other, bool OtherReadOnly>
    constexpr Binding(const Binding<Field, V, Other, OtherReadOnly>& other, OnChange change) noexcept
        : name_{other.name_},
          help_{other.help_},
          field_{other.field_},
          validator_{other.validator_},
          onChange_{change} {}

    [[nodiscard]] Status access(Value& field, detail::Words words, OutputWriter& out) const noexcept {
        const auto print = [&]() noexcept { detail::writeFieldValue(out, field); };
        if constexpr (ReadOnly) {
            return detail::runReadOnly(words, out, name_, detail::VoidFn{print});
        } else {
            std::optional<ValueType> value{};
            const auto parse = [&](std::string_view text) noexcept {
                value = validator_.parse(text);
                if constexpr (kIsText && !requires { validator_.maxLen(); }) {
                    return detail::textFits(value, std::extent_v<Value>);
                } else {
                    return value.has_value();
                }
            };
            const auto commit = [&]() noexcept { store(field, *value); };
            const std::array<detail::ArgView, 1U> views{detail::argViewOf(validator_, ArgKind::Optional)};
            const detail::BindingSteps steps{
                .parse = detail::TextFn{parse}, .commit = detail::VoidFn{commit}, .print = detail::VoidFn{print}};
            return detail::runBinding(views, words, out, name_, steps);
        }
    }

    void store(Value& field, const ValueType& value) const noexcept {
        if constexpr (kIsText) {
            detail::copyText(std::span<char>{field}, value);
        } else {
            field = value;
        }
        if constexpr (!std::is_same_v<OnChange, detail::NoChange>) {
            onChange_(value);
        }
    }

    static Status runOf(const void* self, detail::Words words, OutputWriter& out, void* context) noexcept {
        return static_cast<const Binding*>(self)->run(words, out, context);
    }

    static std::size_t countOf(const void* /*self*/) noexcept { return ReadOnly ? 0U : 1U; }

    static detail::ArgView argOf(const void* self, std::size_t /*index*/) noexcept {
        return detail::argViewOf(static_cast<const Binding*>(self)->validator_, ArgKind::Optional);
    }

    // A read-only binding takes no argument, so it has no argument accessor.
    [[nodiscard]] static consteval detail::ArgOp argOp() noexcept {
        if constexpr (ReadOnly) {
            return nullptr;
        } else {
            return &argOf;
        }
    }

    static constexpr detail::NodeOps kOps{.run = &runOf, .count = &countOf, .child = nullptr, .arg = argOp()};

    std::string_view name_;
    std::string_view help_;
    Field field_;
    V validator_;
    [[no_unique_address]] OnChange onChange_;
};

template <typename Field, typename V>
[[nodiscard]] consteval Binding<Field, V, detail::NoChange> Bind(const Name& name, std::string_view help, Field field,
                                                                 V validator) noexcept {
    using Value = typename detail::FieldTraits<Field>::Value;
    if (field == nullptr) {
        detail::bind_error_null_field();
    }
    if constexpr (std::is_array_v<Value> && requires { validator.maxLen(); }) {
        if (validator.maxLen() >= std::extent_v<Value>) {
            detail::bind_error_string_does_not_fit_field();
        }
    }
    return Binding<Field, V, detail::NoChange>{name, help, field, validator, detail::NoChange{}};
}

template <typename... Entries>
class CommandGroup {
public:
    using ContextType = typename detail::EntryList<Entries...>::ContextType;

    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

    [[nodiscard]] detail::Node node() const noexcept { return entries_.node(name_, help_); }

private:
    // Only Group(), which checks the subcommand names, may build one (review #806).
    template <typename... Es>
    friend consteval CommandGroup<Es...> Group(const Name& name, std::string_view help, Es... entries) noexcept;

    constexpr CommandGroup(const Name& name, std::string_view help, Entries... entries) noexcept
        : name_{name.text()}, help_{help}, entries_{entries...} {}

    std::string_view name_;
    std::string_view help_;
    detail::EntryList<Entries...> entries_;
};

// Group(name, help, entries...): subcommand names must be unique.
template <typename... Entries>
[[nodiscard]] consteval CommandGroup<Entries...> Group(const Name& name, std::string_view help,
                                                       Entries... entries) noexcept {
    const std::array<std::string_view, sizeof...(Entries)> names{entries.name()...};
    if (detail::hasDuplicateName(names)) {
        detail::group_error_duplicate_subcommand();
    }
    return CommandGroup<Entries...>{name, help, entries...};
}

// The command table: dispatch(line, out [, context]) tokenizes the line (quotes
// and escapes decoded into a stack scratch buffer), runs "help [cmd [subcmd]]"
// or walks groups to the command, and reports every error on out.
template <typename... Entries>
class CommandTable {
public:
    using ContextType = typename detail::EntryList<Entries...>::ContextType;

    template <std::size_t MaxTokens = FullConfig.maxTokens, std::size_t MaxLine = FullConfig.maxLineLength>
    [[nodiscard]] Status dispatch(std::string_view line, OutputWriter& out) const noexcept {
        return dispatchWith<MaxTokens, MaxLine>(line, out, nullptr);
    }

    // Member-pointer handlers and bindings run on context: the table's ContextType
    // or a class derived from it (converted before it is type-erased).
    template <std::size_t MaxTokens = FullConfig.maxTokens, std::size_t MaxLine = FullConfig.maxLineLength,
              typename Context>
    [[nodiscard]] Status dispatch(std::string_view line, OutputWriter& out, Context& context) const noexcept {
        static_assert(!std::is_void_v<ContextType>,
                      "CommandSet::dispatch: no member handler or binding needs a context; dispatch(line, out)");
        static_assert(std::is_convertible_v<Context*, ContextType*>,
                      "CommandSet::dispatch: the context must be a non-const object of (a class derived from) the "
                      "handlers' class");
        ContextType& target = context;  // derived-to-base adjustment before type erasure
        return dispatchWith<MaxTokens, MaxLine>(line, out, static_cast<void*>(std::addressof(target)));
    }

    // The table's own Node: an unnamed group whose children are the top-level
    // commands, so a console can hold one whole CommandSet in a single slot.
    [[nodiscard]] detail::Node node() const noexcept { return entries_.node({}, {}); }

    // Candidates for the word being typed (prefix) after the completed words.
    void enumerateCompletions(detail::Words words, std::string_view prefix, CompletionSink emit) const noexcept {
        detail::completeWords(entries_.node({}, {}), words, prefix, emit);
    }

private:
    template <std::size_t MaxTokens, std::size_t MaxLine>
    [[nodiscard]] Status dispatchWith(std::string_view line, OutputWriter& out, void* context) const noexcept {
        std::array<Token, MaxTokens> tokens{};
        std::array<std::string_view, MaxTokens> words{};
        std::array<char, MaxLine> scratch{};
        return detail::dispatchLine(entries_.node({}, {}), line, tokens, words, scratch, out, context);
    }

    // Only CommandSet(), which checks the top-level names, may build one (review #806).
    template <typename... Es>
    friend consteval CommandTable<Es...> CommandSet(Es... entries) noexcept;

    constexpr explicit CommandTable(Entries... entries) noexcept : entries_{entries...} {}

    detail::EntryList<Entries...> entries_;
};

// CommandSet(entries...): top-level names must be unique and must not be "help".
template <typename... Entries>
[[nodiscard]] consteval CommandTable<Entries...> CommandSet(Entries... entries) noexcept {
    const std::array<std::string_view, sizeof...(Entries)> names{entries.name()...};
    if (detail::hasDuplicateName(names)) {
        detail::commandset_error_duplicate_command();
    }
    for (const std::string_view name : names) {
        if (name == "help") {
            detail::commandset_error_reserved_help();
        }
    }
    return CommandTable<Entries...>{entries...};
}

}  // namespace ConsoleCore

#endif  // CONSOLECORE_COMMAND_H
