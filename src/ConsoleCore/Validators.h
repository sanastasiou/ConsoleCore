#ifndef CONSOLECORE_VALIDATORS_H
#define CONSOLECORE_VALIDATORS_H

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "Callback.h"
#include "Enum.h"
#include "Output.h"
#include "Parsers.h"
#include "Types.h"

namespace ConsoleCore {

// Receives each completion candidate (a view valid only during the call).
using CompletionSink = FunctionRef<void(std::string_view)>;

enum class ArgKind : std::uint8_t { Required, Optional, Variadic };

enum class Charset : std::uint8_t { Any, Alnum, Hex, Hostname, Identifier, Printable, Ascii };

using CharPredicate = bool (*)(char) noexcept;

namespace detail {

// Declared, never defined, never constexpr: see Config.h.
void name_error_empty() noexcept;
void name_error_whitespace() noexcept;
void validator_error_min_exceeds_max() noexcept;
void validator_error_nan_bound() noexcept;
void validator_error_step_not_positive() noexcept;
void validator_error_oneof_duplicate() noexcept;
void validator_error_oneof_value_out_of_range() noexcept;
void validator_error_oneof_conflicts_with_rules() noexcept;
void validator_error_min_len_exceeds_max_len() noexcept;
void validator_error_max_bytes_exceeds_capacity() noexcept;
void validator_error_min_count_exceeds_max_count() noexcept;
void validator_error_default_rejected() noexcept;
void validator_error_null_parse_function() noexcept;

// Integers are compared as order-preserving unsigned keys (signed values are
// biased by 2^63), so one non-template rule check serves every integer type.
inline constexpr std::uint64_t kSignBias{std::uint64_t{1U} << 63U};

template <std::integral T>
[[nodiscard]] constexpr std::uint64_t intKey(T value) noexcept {
    if constexpr (std::is_signed_v<T>) {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(value)) ^ kSignBias;
    } else {
        return static_cast<std::uint64_t>(value);
    }
}

struct IntRules {
    std::uint64_t minKey{0U};
    std::uint64_t maxKey{0U};
    std::uint64_t step{0U};  // 0: no step rule
    bool hasRange{false};
    bool isSigned{false};
    IntBase base{IntBase::Auto};  // also the radix of hints and completion candidates
};

[[nodiscard]] constexpr bool intAccepts(const IntRules& rules, std::span<const std::uint64_t> oneOf,
                                        std::uint64_t key) noexcept {
    if (rules.hasRange && ((key < rules.minKey) || (key > rules.maxKey))) {
        return false;
    }
    if (rules.step != 0U) {
        const std::uint64_t zeroKey = rules.isSigned ? kSignBias : 0U;
        const std::uint64_t origin = rules.hasRange ? rules.minKey : zeroKey;
        const std::uint64_t distance = (key >= origin) ? (key - origin) : (origin - key);
        if ((distance % rules.step) != 0U) {
            return false;
        }
    }
    return oneOf.empty() || (std::ranges::find(oneOf, key) != oneOf.end());
}

struct FloatRules {
    double min{0.0};
    double max{0.0};
    bool hasRange{false};
    bool allowNonFinite{false};
};

// NaN is the only value not ordered below +infinity.
[[nodiscard]] constexpr bool isNan(double value) noexcept {
    return !(value <= std::numeric_limits<double>::infinity());
}

[[nodiscard]] constexpr bool floatAccepts(const FloatRules& rules, double value) noexcept {
    constexpr double kMax{std::numeric_limits<double>::max()};
    const bool finite = (value >= -kMax) && (value <= kMax);
    if (!rules.allowNonFinite && !finite) {
        return false;
    }
    return !rules.hasRange || ((value >= rules.min) && (value <= rules.max));
}

[[nodiscard]] constexpr bool isAsciiDigit(char c) noexcept { return (c >= '0') && (c <= '9'); }

[[nodiscard]] constexpr bool isAsciiAlnum(char c) noexcept {
    return isAsciiDigit(c) || ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z'));
}

[[nodiscard]] constexpr bool charAllowed(Charset charset, char c) noexcept {
    switch (charset) {
        case Charset::Alnum:
            return isAsciiAlnum(c);
        case Charset::Hex:
            return isAsciiDigit(c) || ((c >= 'a') && (c <= 'f')) || ((c >= 'A') && (c <= 'F'));
        case Charset::Hostname:
            return isAsciiAlnum(c) || (c == '-') || (c == '.');
        case Charset::Identifier:
            return isAsciiAlnum(c) || (c == '_');
        case Charset::Printable:
            return (c >= ' ') && (c <= '~');
        case Charset::Ascii:
            return static_cast<unsigned char>(c) <= 0x7FU;
        case Charset::Any:
        default:
            return true;
    }
}

inline constexpr std::size_t kUnbounded{std::numeric_limits<std::size_t>::max()};

struct StrRules {
    std::size_t minLen{0U};
    std::size_t maxLen{kUnbounded};
    Charset charset{Charset::Any};
    CharPredicate predicate{nullptr};
};

[[nodiscard]] constexpr bool strAccepts(const StrRules& rules, std::string_view text) noexcept {
    if ((text.size() < rules.minLen) || (text.size() > rules.maxLen)) {
        return false;
    }
    return std::ranges::all_of(text, [&rules](char c) noexcept {
        return charAllowed(rules.charset, c) && ((rules.predicate == nullptr) || rules.predicate(c));
    });
}

// Runtime helpers (Validators.cpp): help hints and completion candidates.
void writeIntHint(OutputWriter& out, const IntRules& rules, std::span<const std::uint64_t> oneOf) noexcept;
void completeIntChoices(const IntRules& rules, std::span<const std::uint64_t> oneOf, std::string_view prefix,
                        CompletionSink emit) noexcept;
void writeFloatHint(OutputWriter& out, const FloatRules& rules) noexcept;
void writeStrHint(OutputWriter& out, const StrRules& rules) noexcept;
void writeHexBytesHint(OutputWriter& out, std::size_t minBytes, std::size_t maxBytes) noexcept;
void writeBoolHint(OutputWriter& out, bool strict) noexcept;
void completeBool(std::string_view prefix, CompletionSink emit) noexcept;
void emitIfPrefix(std::string_view candidate, std::string_view prefix, bool caseSensitive,
                  CompletionSink emit) noexcept;

template <typename V>
concept HasCompletions = requires(const V& validator, std::string_view prefix, CompletionSink emit) {
    validator.enumerateCompletions(prefix, emit);
};

// Tab candidates of a validator; none when it has no enumerateCompletions.
template <typename V>
void completeWith(const V& validator, std::string_view prefix, CompletionSink emit) noexcept {
    if constexpr (HasCompletions<V>) {
        validator.enumerateCompletions(prefix, emit);
    }
}

}  // namespace detail

// A command / group / argument name, checked where it is written: non-empty and
// free of whitespace. Implicit by design so a string literal converts at compile time.
class Name {
public:
    // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions)
    consteval Name(  // cppcheck-suppress noExplicitConstructor
        const char* text) noexcept
        : text_{text} {
        if (text_.empty()) {
            detail::name_error_empty();
        }
        if (detail::hasWhitespace(text_)) {
            detail::name_error_whitespace();
        }
    }

    [[nodiscard]] constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// Shared by every validator: the argument name. Validators with Tab candidates
// add enumerateCompletions(prefix, emit).
class ArgBase {
public:
    [[nodiscard]] constexpr std::string_view name() const noexcept { return name_; }

protected:
    constexpr explicit ArgBase(const Name& name) noexcept : name_{name.text()} {}
    constexpr explicit ArgBase(std::string_view name) noexcept : name_{name} {}

private:
    std::string_view name_;
};

template <typename T, std::size_t N = 0U>
class IntArg : public ArgBase {
    static_assert(std::is_integral_v<T> && !std::is_same_v<T, bool>, "Int<T>: T must be a non-bool integer type");

public:
    using ValueType = T;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit IntArg(const Name& name) noexcept : ArgBase{name} { rules_.isSigned = std::is_signed_v<T>; }

    [[nodiscard]] consteval IntArg range(T low, T high) const noexcept {
        if (low > high) {
            detail::validator_error_min_exceeds_max();
        }
        IntArg copy{*this};
        copy.rules_.minKey = detail::intKey(low);
        copy.rules_.maxKey = detail::intKey(high);
        copy.rules_.hasRange = true;
        if (N > 0U) {
            checkOneOfRules(copy.rules_, copy.oneOf_);
        }
        return copy;
    }

    [[nodiscard]] consteval IntArg step(T stride) const noexcept {
        if (!(stride > T{0})) {
            detail::validator_error_step_not_positive();
        }
        IntArg copy{*this};
        copy.rules_.step = static_cast<std::uint64_t>(stride);
        if (N > 0U) {
            checkOneOfRules(copy.rules_, copy.oneOf_);
        }
        return copy;
    }

    template <std::integral... Vs>
    [[nodiscard]] consteval IntArg<T, sizeof...(Vs)> oneOf(Vs... values) const noexcept {
        static_assert(sizeof...(Vs) > 0U, "oneOf: needs at least one value");
        static_assert(N == 0U, "oneOf: may be applied only once");
        const std::array<std::uint64_t, sizeof...(Vs)> keys{checkedKey(values)...};
        for (std::size_t i{0U}; i < keys.size(); ++i) {
            for (std::size_t j{0U}; j < i; ++j) {
                if (keys.at(i) == keys.at(j)) {
                    detail::validator_error_oneof_duplicate();
                }
            }
        }
        checkOneOfRules(rules_, keys);
        return IntArg<T, sizeof...(Vs)>{*this, keys};
    }

    [[nodiscard]] consteval IntArg base(IntBase radix) const noexcept {
        IntArg copy{*this};
        copy.rules_.base = radix;
        return copy;
    }

    [[nodiscard]] constexpr bool accepts(T value) const noexcept {
        return detail::intAccepts(rules_, oneOf_, detail::intKey(value));
    }

    [[nodiscard]] std::optional<T> parse(std::string_view text) const noexcept {
        const std::optional<T> value = parseInt<T>(text, rules_.base);
        if (value.has_value() && accepts(*value)) {
            return value;
        }
        return std::nullopt;
    }

    void writeHint(OutputWriter& out) const noexcept { detail::writeIntHint(out, rules_, oneOf_); }

    void enumerateCompletions(std::string_view prefix, CompletionSink emit) const noexcept {
        detail::completeIntChoices(rules_, oneOf_, prefix, emit);
    }

private:
    template <typename U, std::size_t M>
    friend class IntArg;

    template <std::size_t M>
    consteval IntArg(const IntArg<T, M>& other, const std::array<std::uint64_t, N>& keys) noexcept
        : ArgBase{other.name()}, rules_{other.rules_}, oneOf_{keys} {}

    // Every oneOf key must also satisfy the range/step rules, so hints and Tab
    // candidates (which emit oneOf verbatim) never offer a value parse() rejects.
    // consteval: runs at build time, costs no flash or RAM and adds no runtime branch.
    static consteval void checkOneOfRules(const detail::IntRules& rules,
                                          std::span<const std::uint64_t> oneOf) noexcept {
        for (const std::uint64_t key : oneOf) {
            if (!detail::intAccepts(rules, {}, key)) {
                detail::validator_error_oneof_conflicts_with_rules();
            }
        }
    }

    template <std::integral V>
    [[nodiscard]] static consteval std::uint64_t checkedKey(V value) noexcept {
        if (!std::in_range<T>(value)) {
            detail::validator_error_oneof_value_out_of_range();
        }
        return detail::intKey(static_cast<T>(value));
    }

    detail::IntRules rules_{};
    std::array<std::uint64_t, N> oneOf_{};
};

template <std::floating_point T>
class FloatArg : public ArgBase {
public:
    using ValueType = T;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit FloatArg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] consteval FloatArg range(T low, T high) const noexcept {
        if (detail::isNan(static_cast<double>(low)) || detail::isNan(static_cast<double>(high))) {
            detail::validator_error_nan_bound();
        }
        if (low > high) {
            detail::validator_error_min_exceeds_max();
        }
        FloatArg copy{*this};
        copy.rules_.min = static_cast<double>(low);
        copy.rules_.max = static_cast<double>(high);
        copy.rules_.hasRange = true;
        return copy;
    }

    [[nodiscard]] consteval FloatArg allowNonFinite() const noexcept {
        FloatArg copy{*this};
        copy.rules_.allowNonFinite = true;
        return copy;
    }

    [[nodiscard]] constexpr bool accepts(T value) const noexcept {
        return detail::floatAccepts(rules_, static_cast<double>(value));
    }

    [[nodiscard]] std::optional<T> parse(std::string_view text) const noexcept {
        const std::optional<T> value = parseFloat<T>(text, rules_.allowNonFinite);
        if (value.has_value() && accepts(*value)) {
            return value;
        }
        return std::nullopt;
    }

    void writeHint(OutputWriter& out) const noexcept { detail::writeFloatHint(out, rules_); }

private:
    detail::FloatRules rules_{};
};

class BoolArg : public ArgBase {
public:
    using ValueType = bool;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit BoolArg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] consteval BoolArg strict() const noexcept {
        BoolArg copy{*this};
        copy.strict_ = true;
        return copy;
    }

    [[nodiscard]] std::optional<bool> parse(std::string_view text) const noexcept { return parseBool(text, strict_); }

    void writeHint(OutputWriter& out) const noexcept { detail::writeBoolHint(out, strict_); }

    static void enumerateCompletions(std::string_view prefix, CompletionSink emit) noexcept {
        detail::completeBool(prefix, emit);
    }

private:
    bool strict_{false};
};

// Yields a view of the (unescaped) token: valid for the duration of the handler call.
class StrArg : public ArgBase {
public:
    using ValueType = std::string_view;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit StrArg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] consteval StrArg len(std::size_t shortest, std::size_t longest) const noexcept {
        if (shortest > longest) {
            detail::validator_error_min_len_exceeds_max_len();
        }
        StrArg copy{*this};
        copy.rules_.minLen = shortest;
        copy.rules_.maxLen = longest;
        return copy;
    }

    [[nodiscard]] consteval StrArg charset(Charset allowed) const noexcept {
        StrArg copy{*this};
        copy.rules_.charset = allowed;
        return copy;
    }

    [[nodiscard]] consteval StrArg predicate(CharPredicate accept) const noexcept {
        StrArg copy{*this};
        copy.rules_.predicate = accept;
        return copy;
    }

    [[nodiscard]] constexpr std::size_t maxLen() const noexcept { return rules_.maxLen; }

    [[nodiscard]] constexpr bool accepts(std::string_view text) const noexcept {
        return detail::strAccepts(rules_, text);
    }

    [[nodiscard]] std::optional<std::string_view> parse(std::string_view text) const noexcept {
        if (accepts(text)) {
            return text;
        }
        return std::nullopt;
    }

    void writeHint(OutputWriter& out) const noexcept { detail::writeStrHint(out, rules_); }

private:
    detail::StrRules rules_{};
};

template <typename E>
class EnumArg : public ArgBase {
public:
    using ValueType = E;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit EnumArg(const Name& name) noexcept : ArgBase{name} {}

    // Only mapped enumerators are valid values (checks Opt(Enum<E>(...)).defaulted(v)).
    [[nodiscard]] static constexpr bool accepts(E value) noexcept {
        return std::ranges::any_of(EnumTraits<E>::entries,
                                   [value](const EnumEntry<E>& entry) noexcept { return entry.value == value; });
    }

    [[nodiscard]] consteval EnumArg caseSensitive() const noexcept {
        EnumArg copy{*this};
        copy.caseSensitive_ = true;
        return copy;
    }

    [[nodiscard]] std::optional<E> parse(std::string_view text) const noexcept {
        return parseEnum<E>(text, caseSensitive_);
    }

    static void writeHint(OutputWriter& out) noexcept { writeEnumOptions<E>(out); }

    void enumerateCompletions(std::string_view prefix, CompletionSink emit) const noexcept {
        for (const EnumEntry<E>& entry : EnumTraits<E>::entries) {
            detail::emitIfPrefix(entry.name, prefix, caseSensitive_, emit);
        }
    }

private:
    bool caseSensitive_{false};
};

class IPv4Arg : public ArgBase {
public:
    using ValueType = IPv4Addr;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit IPv4Arg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] static std::optional<IPv4Addr> parse(std::string_view text) noexcept { return parseIPv4(text); }

    static void writeHint(OutputWriter& out) noexcept { out.write("ipv4"); }
};

class MacArg : public ArgBase {
public:
    using ValueType = MacAddress;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit MacArg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] static std::optional<MacAddress> parse(std::string_view text) noexcept { return parseMac(text); }

    static void writeHint(OutputWriter& out) noexcept { out.write("mac"); }
};

template <std::size_t MaxN>
class HexBytesArg : public ArgBase {
public:
    using ValueType = FixedBytes<MaxN>;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval explicit HexBytesArg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] consteval HexBytesArg len(std::size_t minBytes, std::size_t maxBytes) const noexcept {
        if (minBytes > maxBytes) {
            detail::validator_error_min_len_exceeds_max_len();
        }
        if (maxBytes > MaxN) {
            detail::validator_error_max_bytes_exceeds_capacity();
        }
        HexBytesArg copy{*this};
        copy.minBytes_ = minBytes;
        copy.maxBytes_ = maxBytes;
        return copy;
    }

    [[nodiscard]] constexpr bool accepts(const FixedBytes<MaxN>& value) const noexcept {
        return (value.size >= minBytes_) && (value.size <= maxBytes_);
    }

    [[nodiscard]] std::optional<FixedBytes<MaxN>> parse(std::string_view text) const noexcept {
        const std::optional<FixedBytes<MaxN>> value = parseHexBytes<MaxN>(text);
        if (value.has_value() && accepts(*value)) {
            return value;
        }
        return std::nullopt;
    }

    void writeHint(OutputWriter& out) const noexcept { detail::writeHexBytesHint(out, minBytes_, maxBytes_); }

private:
    std::size_t minBytes_{0U};
    std::size_t maxBytes_{MaxN};
};

template <typename T>
class CustomArg : public ArgBase {
public:
    using ValueType = T;
    using ParseFn = std::optional<T> (*)(std::string_view) noexcept;
    using ValidateFn = bool (*)(const T&) noexcept;
    using CompleteFn = void (*)(std::string_view, CompletionSink) noexcept;
    static constexpr ArgKind kKind{ArgKind::Required};

    consteval CustomArg(const Name& name, ParseFn parseFn, ValidateFn validateFn, std::string_view hint) noexcept
        : ArgBase{name}, parse_{parseFn}, validate_{validateFn}, hint_{hint} {
        if (parseFn == nullptr) {
            detail::validator_error_null_parse_function();
        }
    }

    [[nodiscard]] consteval CustomArg completer(CompleteFn complete) const noexcept {
        CustomArg copy{*this};
        copy.complete_ = complete;
        return copy;
    }

    [[nodiscard]] constexpr bool accepts(const T& value) const noexcept {
        return (validate_ == nullptr) || validate_(value);
    }

    [[nodiscard]] std::optional<T> parse(std::string_view text) const noexcept {
        const std::optional<T> value = parse_(text);
        if (value.has_value() && accepts(*value)) {
            return value;
        }
        return std::nullopt;
    }

    void writeHint(OutputWriter& out) const noexcept { out.write(hint_); }

    void enumerateCompletions(std::string_view prefix, CompletionSink emit) const noexcept {
        if (complete_ != nullptr) {
            complete_(prefix, emit);
        }
    }

private:
    ParseFn parse_;
    ValidateFn validate_;
    std::string_view hint_;
    CompleteFn complete_{nullptr};
};

template <typename V>
concept CheckedValidator = requires(const V& validator, const typename V::ValueType& value) {
    { validator.accepts(value) } -> std::same_as<bool>;
};

// Opt(V).defaulted(v): absent argument -> v (checked against V at compile time).
template <typename V>
class DefaultedArg {
public:
    using ValueType = typename V::ValueType;
    static constexpr ArgKind kKind{ArgKind::Optional};

    [[nodiscard]] constexpr std::string_view name() const noexcept { return inner_.name(); }

    [[nodiscard]] std::optional<ValueType> take(std::span<const std::string_view> words,
                                                std::size_t index) const noexcept {
        if (index >= words.size()) {
            return default_;
        }
        return inner_.parse(words[index]);
    }

    void writeHint(OutputWriter& out) const noexcept { inner_.writeHint(out); }

    void enumerateCompletions(std::string_view prefix, CompletionSink emit) const noexcept {
        detail::completeWith(inner_, prefix, emit);
    }

private:
    // Only OptArg::defaulted(), which checks the fallback against V, may build one (review #806).
    template <typename U>
    friend class OptArg;

    constexpr DefaultedArg(V inner, ValueType fallback) noexcept : inner_{inner}, default_{fallback} {}

    V inner_;
    ValueType default_;
};

// Opt(V): absent argument -> std::nullopt.
template <typename V>
class OptArg {
    static_assert(V::kKind == ArgKind::Required, "Opt: wraps a single-token validator");

public:
    using ValueType = std::optional<typename V::ValueType>;
    static constexpr ArgKind kKind{ArgKind::Optional};

    constexpr explicit OptArg(V inner) noexcept : inner_{inner} {}

    [[nodiscard]] consteval DefaultedArg<V> defaulted(typename V::ValueType fallback) const noexcept {
        if constexpr (CheckedValidator<V>) {
            if (!inner_.accepts(fallback)) {
                detail::validator_error_default_rejected();
            }
        }
        return DefaultedArg<V>{inner_, fallback};
    }

    [[nodiscard]] constexpr std::string_view name() const noexcept { return inner_.name(); }

    [[nodiscard]] std::optional<ValueType> take(std::span<const std::string_view> words,
                                                std::size_t index) const noexcept {
        if (index >= words.size()) {
            return ValueType{};
        }
        const std::optional<typename V::ValueType> value = inner_.parse(words[index]);
        if (!value.has_value()) {
            return std::nullopt;
        }
        return ValueType{*value};
    }

    void writeHint(OutputWriter& out) const noexcept { inner_.writeHint(out); }

    void enumerateCompletions(std::string_view prefix, CompletionSink emit) const noexcept {
        detail::completeWith(inner_, prefix, emit);
    }

private:
    V inner_;
};

// The remaining tokens, as views valid for the duration of the handler call.
class VariadicArg : public ArgBase {
public:
    using ValueType = std::span<const std::string_view>;
    static constexpr ArgKind kKind{ArgKind::Variadic};

    consteval explicit VariadicArg(const Name& name) noexcept : ArgBase{name} {}

    [[nodiscard]] consteval VariadicArg minCount(std::size_t count) const noexcept {
        return withCounts(count, maxCount_);
    }

    [[nodiscard]] consteval VariadicArg maxCount(std::size_t count) const noexcept {
        return withCounts(minCount_, count);
    }

    [[nodiscard]] constexpr std::size_t minimum() const noexcept { return minCount_; }
    [[nodiscard]] constexpr std::size_t maximum() const noexcept { return maxCount_; }

    // Empty when preceding optional arguments were omitted (index past the end).
    [[nodiscard]] static std::optional<ValueType> take(std::span<const std::string_view> words,
                                                       std::size_t index) noexcept {
        return words.subspan(std::min(index, words.size()));
    }

    static void writeHint(OutputWriter& out) noexcept { out.write("str"); }

private:
    [[nodiscard]] consteval VariadicArg withCounts(std::size_t low, std::size_t high) const noexcept {
        if (low > high) {
            detail::validator_error_min_count_exceeds_max_count();
        }
        VariadicArg copy{*this};
        copy.minCount_ = low;
        copy.maxCount_ = high;
        return copy;
    }

    std::size_t minCount_{0U};
    std::size_t maxCount_{detail::kUnbounded};
};

template <std::integral T>
[[nodiscard]] consteval IntArg<T> Int(const Name& name) noexcept {
    return IntArg<T>{name};
}

template <std::floating_point T>
[[nodiscard]] consteval FloatArg<T> Float(const Name& name) noexcept {
    return FloatArg<T>{name};
}

[[nodiscard]] consteval BoolArg Bool(const Name& name) noexcept { return BoolArg{name}; }

[[nodiscard]] consteval StrArg Str(const Name& name) noexcept { return StrArg{name}; }

template <typename E>
[[nodiscard]] consteval EnumArg<E> Enum(const Name& name) noexcept {
    static_assert(std::is_enum_v<E>, "Enum<E>: E must be an enumeration with EnumTraits<E>");
    return EnumArg<E>{name};
}

[[nodiscard]] consteval IPv4Arg IPv4(const Name& name) noexcept { return IPv4Arg{name}; }

[[nodiscard]] consteval MacArg MacAddr(const Name& name) noexcept { return MacArg{name}; }

template <std::size_t MaxN>
[[nodiscard]] consteval HexBytesArg<MaxN> HexBytes(const Name& name) noexcept {
    return HexBytesArg<MaxN>{name};
}

template <typename V>
[[nodiscard]] consteval OptArg<V> Opt(V inner) noexcept {
    return OptArg<V>{inner};
}

[[nodiscard]] consteval VariadicArg Variadic(const Name& name) noexcept { return VariadicArg{name}; }

template <typename T>
[[nodiscard]] consteval CustomArg<T> Custom(const Name& name, typename CustomArg<T>::ParseFn parseFn,
                                            typename CustomArg<T>::ValidateFn validateFn,
                                            std::string_view hint) noexcept {
    return CustomArg<T>{name, parseFn, validateFn, hint};
}

}  // namespace ConsoleCore

#endif  // CONSOLECORE_VALIDATORS_H
