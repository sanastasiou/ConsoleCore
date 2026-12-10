#ifndef MOCK_STREAM_H
#define MOCK_STREAM_H

// Lightweight stand-in for Arduino Core 3.x <Stream.h> used to unit-test
// ConsoleCore/ArduinoStream.h natively (no Arduino toolchain). It carries only the
// Stream/Print API the adapter touches, plus deterministic test hooks, and is kept
// strict-warning / cppcheck clean. Not a real Stream: no inheritance, no ring buffer.
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>

class Stream {
public:
    // --- RX control (drive the adapter's readByte path) ---------------------
    void setAvailable(int n) noexcept { available_ = n; }
    void queueRx(std::string_view bytes) noexcept {
        rxLen_ = (bytes.size() < kRxCap) ? bytes.size() : kRxCap;
        for (std::size_t i = 0U; i < rxLen_; ++i) {
            rx_[i] = static_cast<std::uint8_t>(bytes[i]);
        }
        rxPos_ = 0U;
    }
    void forceReadNegative(bool on) noexcept { forceReadNeg_ = on; }

    // --- TX capture ---------------------------------------------------------
    [[nodiscard]] std::string_view tx() const noexcept { return std::string_view{tx_, txLen_}; }
    void clearTx() noexcept { txLen_ = 0U; }
    [[nodiscard]] int flushCount() const noexcept { return flushCount_; }

    // --- scripted TX returns (deterministic partial / stall / overrun) -------
    // An empty script accepts the whole request, like the real Print. Each scripted
    // entry is the byte count one buffer write() reports, so a partial write of 3
    // followed by 2 drives the adapter's retry loop; 0 stalls it; more than the
    // request mimics an over-eager driver. Only the buffer overloads are scripted:
    // a single-char write always takes the byte, like Print::write(uint8_t).
    void scriptWrites(std::initializer_list<std::size_t> returns) noexcept {
        writeScriptLen_ = 0U;
        for (const std::size_t ret : returns) {
            if (writeScriptLen_ < kWriteScriptCap) {
                writeResponses_[writeScriptLen_++] = ret;
            }
        }
        writeCall_ = 0U;
    }
    void clearWriteScript() noexcept {
        writeScriptLen_ = 0U;
        writeCall_ = 0U;
    }
    [[nodiscard]] std::size_t writeCalls() const noexcept { return writeCall_; }

    // --- the Stream/Print API the adapter uses ------------------------------
    [[nodiscard]] int available() const noexcept { return available_; }
    [[nodiscard]] int read() noexcept {
        if (forceReadNeg_) {
            return -1;
        }
        if (rxPos_ >= rxLen_) {
            return -1;
        }
        return static_cast<int>(rx_[rxPos_++]);
    }
    std::size_t write(std::uint8_t c) noexcept { return append(&c, 1U, false); }
    std::size_t write(const char* data, std::size_t n) noexcept {
        return append(reinterpret_cast<const std::uint8_t*>(data), n, true);  // NOLINT: mock only
    }
    std::size_t write(const std::uint8_t* data, std::size_t n) noexcept { return append(data, n, true); }
    void flush() noexcept { ++flushCount_; }

private:
    static constexpr std::size_t kRxCap{256U};
    static constexpr std::size_t kTxCap{1024U};
    static constexpr std::size_t kWriteScriptCap{8U};

    // Records only the bytes the scripted return claims were sent, so a partial
    // write leaves the tail for the adapter's next retry.
    std::size_t append(const std::uint8_t* data, std::size_t n, bool scripted) noexcept {
        const std::size_t sent = scriptReturn(scripted, n);
        const std::size_t room = kTxCap - txLen_;
        const std::size_t logged = (sent < n) ? sent : n;
        const std::size_t take = (logged < room) ? logged : room;
        for (std::size_t i = 0U; i < take; ++i) {
            tx_[txLen_ + i] = static_cast<char>(data[i]);
        }
        txLen_ += take;
        return sent;
    }

    // Counts every buffer write (scripted or not), so a stall proves it broke after
    // one call instead of spinning.
    std::size_t scriptReturn(bool scripted, std::size_t n) noexcept {
        if (!scripted) {
            return n;
        }
        const std::size_t index = writeCall_;
        ++writeCall_;
        return (index < writeScriptLen_) ? writeResponses_[index] : n;
    }

    int available_{0};
    std::uint8_t rx_[kRxCap]{};
    std::size_t rxPos_{0U};
    std::size_t rxLen_{0U};
    bool forceReadNeg_{false};
    char tx_[kTxCap]{};
    std::size_t txLen_{0U};
    std::size_t writeResponses_[kWriteScriptCap]{};
    std::size_t writeScriptLen_{0U};
    std::size_t writeCall_{0U};
    int flushCount_{0};
};

#endif  // MOCK_STREAM_H
