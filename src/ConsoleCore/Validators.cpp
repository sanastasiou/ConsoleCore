#include "Validators.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace ConsoleCore::detail {

namespace {

constexpr std::size_t kNumberText{72U};  // "-0b" + 64 binary digits + margin

constexpr std::array<std::string_view, 7U> kCharsetNames{"",           "alnum",     "hex",  "hostname",
                                                         "identifier", "printable", "ascii"};

// Collects formatted text so OutputWriter's number formatting is reused for
// completion candidates (one owner of number formatting).
class TextBuffer final : public IOutput {
public:
    void write(std::string_view data) noexcept override {
        const std::size_t count = std::min(data.size(), buffer_.size() - length_);
        static_cast<void>(std::copy_n(data.begin(), count, std::span<char>{buffer_}.subspan(length_).begin()));
        length_ += count;
    }

    [[nodiscard]] std::string_view text() const noexcept { return std::string_view{buffer_.data(), length_}; }

private:
    std::array<char, kNumberText> buffer_{};
    std::size_t length_{0U};
};

// Writes the value of an order key in the rule's radix, in the exact form the
// parser reads back: [-][0x|0b]digits.
void writeIntKey(OutputWriter& out, std::uint64_t key, const IntRules& rules) noexcept {
    const bool negative = rules.isSigned && (key < kSignBias);
    const std::uint64_t bits = rules.isSigned ? (key ^ kSignBias) : key;
    const std::uint64_t magnitude = negative ? (0U - bits) : bits;
    if (negative) {
        out.putChar('-');
    }
    switch (rules.base) {
        case IntBase::Hex:
            out.writeHex(magnitude);
            break;
        case IntBase::Bin:
            out.writeBinary(magnitude);
            break;
        case IntBase::Auto:
        case IntBase::Dec:
        default:
            out.writeUnsigned(magnitude);
            break;
    }
}

void writeRangeSuffix(OutputWriter& out, std::size_t low, std::size_t high) noexcept {
    out.putChar(' ');
    out.writeUnsigned(low);
    out.write("..");
    out.writeUnsigned(high);
}

}  // namespace

void writeIntHint(OutputWriter& out, const IntRules& rules, std::span<const std::uint64_t> oneOf) noexcept {
    if (!oneOf.empty()) {
        std::string_view separator{};
        for (const std::uint64_t key : oneOf) {
            out.write(separator);
            writeIntKey(out, key, rules);
            separator = "|";
        }
        return;
    }
    out.write("int");
    if (rules.hasRange) {
        out.putChar(' ');
        writeIntKey(out, rules.minKey, rules);
        out.write("..");
        writeIntKey(out, rules.maxKey, rules);
    }
    if (rules.step != 0U) {
        out.write(" step ");
        out.writeUnsigned(rules.step);
    }
}

void completeIntChoices(const IntRules& rules, std::span<const std::uint64_t> oneOf, std::string_view prefix,
                        CompletionSink emit) noexcept {
    for (const std::uint64_t key : oneOf) {
        TextBuffer text;
        OutputWriter out{text, false};
        writeIntKey(out, key, rules);
        emitIfPrefix(text.text(), prefix, false, emit);  // 0x/0b and hex digits match either case
    }
}

void writeFloatHint(OutputWriter& out, const FloatRules& rules) noexcept {
    out.write("float");
    if (rules.hasRange) {
        out.putChar(' ');
        out.writeFloat(rules.min);
        out.write("..");
        out.writeFloat(rules.max);
    }
}

void writeStrHint(OutputWriter& out, const StrRules& rules) noexcept {
    out.write("str");
    if ((rules.minLen != 0U) || (rules.maxLen != kUnbounded)) {
        writeRangeSuffix(out, rules.minLen, rules.maxLen);
    }
    if (rules.charset != Charset::Any) {
        out.putChar(' ');
        out.write(std::span<const std::string_view>{kCharsetNames}[static_cast<std::size_t>(rules.charset)]);
    }
}

void writeHexBytesHint(OutputWriter& out, std::size_t minBytes, std::size_t maxBytes) noexcept {
    out.write("hex");
    writeRangeSuffix(out, minBytes, maxBytes);
}

void writeBoolHint(OutputWriter& out, bool strict) noexcept { out.write(strict ? "true|false" : "bool"); }

void completeBool(std::string_view prefix, CompletionSink emit) noexcept {
    emitIfPrefix("true", prefix, false, emit);
    emitIfPrefix("false", prefix, false, emit);
}

void emitIfPrefix(std::string_view candidate, std::string_view prefix, bool caseSensitive,
                  CompletionSink emit) noexcept {
    if ((candidate.size() >= prefix.size()) && namesEqual(candidate.substr(0U, prefix.size()), prefix, caseSensitive)) {
        emit(candidate);
    }
}

}  // namespace ConsoleCore::detail
