// 100% line / function / branch coverage for the two strictly-opt-in platform
// adapters (ArduinoStream.h, EspIdfUart.h) against the native Arduino/ESP-IDF mocks:
// every readByte / write / putChar / flush branch, the rvalue-protection ctors, and an
// end-to-end attach() that feeds and executes a command through each adapter.
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "ConsoleCore.h"
#include "ConsoleCore/ArduinoStream.h"
#include "ConsoleCore/EspIdfUart.h"
#include "test_harness.h"

namespace {

using namespace ConsoleCore;

// A command with no arguments whose handler emits a token the input echo never
// produces, so the console tests can assert on it without stripping the echo.
constexpr auto kRunCmd = Cmd("status", "Run", Args(), [](OutputWriter& out) { out.println("RUN_OK"); });

// Drains a console through its attached IInput adapter (poll reads until it reports none).
template <ConsoleConfig Cfg>
void drain(Console<Cfg>& console) noexcept {
    for (int guard = 0; guard < 16; ++guard) {
        if (console.poll() == 0U) {
            break;
        }
    }
}

}  // namespace

// --- ArduinoStreamAdapter ----------------------------------------------------

TEST_CASE(arduino_adapter_read_empty) {
    Stream serial;
    serial.setAvailable(0);
    ArduinoStreamAdapter io{serial};
    CHECK(io.readByte() == -1);
}

TEST_CASE(arduino_adapter_read_byte_and_high_bits) {
    Stream serial;
    serial.queueRx(std::string_view{"\x00\x7F\x80\xFF", 4U});
    serial.setAvailable(4);
    ArduinoStreamAdapter io{serial};
    CHECK(io.readByte() == 0);
    CHECK(io.readByte() == 127);
    CHECK(io.readByte() == 128);  // 0x80 stays positive
    CHECK(io.readByte() == 255);  // 0xFF stays positive: no signed-char sign extension
}

TEST_CASE(arduino_adapter_read_race_minus_one) {
    Stream serial;
    serial.setAvailable(5);
    serial.forceReadNegative(true);  // available() > 0 but read() reports -1
    ArduinoStreamAdapter io{serial};
    CHECK(io.readByte() == -1);
}

TEST_CASE(arduino_adapter_write_putchar_flush) {
    Stream serial;
    ArduinoStreamAdapter io{serial};
    io.write(std::string_view{});  // empty: the retry loop never runs
    CHECK(serial.tx().empty());
    CHECK(serial.writeCalls() == 0U);
    io.write("hey");  // unscripted: the stream accepts the whole request
    CHECK(serial.tx() == "hey");
    CHECK(serial.writeCalls() == 1U);
    io.putChar('!');
    CHECK(serial.tx() == "hey!");
    io.flush();
    CHECK(serial.flushCount() == 1);
}

TEST_CASE(arduino_adapter_write_partial_then_complete) {
    Stream serial;
    serial.scriptWrites({3U, 2U});  // a full FIFO takes 3 of 5, then the 2-byte tail
    ArduinoStreamAdapter io{serial};
    io.write("abcde");
    CHECK(serial.tx() == "abcde");
    CHECK(serial.writeCalls() == 2U);  // the tail is asked for once, not re-asked after
}

TEST_CASE(arduino_adapter_write_stall_breaks_loop) {
    Stream serial;
    serial.scriptWrites({0U});  // a driver that takes nothing must not spin the loop
    ArduinoStreamAdapter io{serial};
    io.write("abc");
    CHECK(serial.tx().empty());
    CHECK(serial.writeCalls() == 1U);
}

TEST_CASE(arduino_adapter_write_buggy_overrun) {
    Stream serial;
    serial.scriptWrites({99U});  // driver claims more than it was asked for
    ArduinoStreamAdapter io{serial};
    io.write("hello");  // 99 >= 5 -> break, no overshoot
    CHECK(serial.tx() == "hello");
    CHECK(serial.writeCalls() == 1U);
}

TEST_CASE(arduino_adapter_attach_and_execute) {
    Stream serial;
    serial.queueRx("status\r");
    serial.setAvailable(1);
    ArduinoStreamAdapter io{serial};
    Console<MinimalConfig> console{"> "};
    attach(console, io);
    CHECK(console.add(kRunCmd));
    drain(console);
    CHECK(serial.tx().find("RUN_OK") != std::string_view::npos);
}

// --- EspIdfUartAdapter -------------------------------------------------------

TEST_CASE(espidf_adapter_read_byte) {
    MockEspIdfUart::g.reset();
    EspIdfUartAdapter io{UART_NUM_0};
    MockEspIdfUart::g.readReturn = 0;  // nothing received
    CHECK(io.readByte() == -1);
    MockEspIdfUart::g.readReturn = 1;
    MockEspIdfUart::g.rxByte = 0xAB;  // high byte preserved, no sign extension
    CHECK(io.readByte() == 0xAB);
    MockEspIdfUart::g.readReturn = -1;  // driver error
    CHECK(io.readByte() == -1);
}

TEST_CASE(espidf_adapter_write_full) {
    MockEspIdfUart::g.reset();
    EspIdfUartAdapter io{UART_NUM_0};
    io.write(std::string_view{});  // empty: the write loop never runs
    CHECK(MockEspIdfUart::g.tx().empty());
    io.write("abc");  // unscripted: driver reports the whole request
    CHECK(MockEspIdfUart::g.tx() == "abc");
}

TEST_CASE(espidf_adapter_write_partial_then_complete) {
    MockEspIdfUart::g.reset();
    MockEspIdfUart::g.writeResponses[0] = 2;  // short write: advance 2 < 5
    MockEspIdfUart::g.writeResponses[1] = 3;  // advances to the end of the 3-char remainder
    MockEspIdfUart::g.writeScriptLen = 2U;
    EspIdfUartAdapter io{UART_NUM_0};
    io.write("abcde");
    CHECK(MockEspIdfUart::g.tx() == "abcde");
}

TEST_CASE(espidf_adapter_write_buggy_overrun) {
    MockEspIdfUart::g.reset();
    MockEspIdfUart::g.writeResponses[0] = 99;  // driver claims more than asked
    MockEspIdfUart::g.writeScriptLen = 1U;
    EspIdfUartAdapter io{UART_NUM_0};
    io.write("abcde");  // advance 99 >= chunk 5 -> break, no overshoot
    CHECK(MockEspIdfUart::g.tx() == "abcde");
}

TEST_CASE(espidf_adapter_write_error_and_stall) {
    MockEspIdfUart::g.reset();
    MockEspIdfUart::g.writeResponses[0] = -1;  // driver error
    MockEspIdfUart::g.writeScriptLen = 1U;
    EspIdfUartAdapter io{UART_NUM_0};
    io.write("abc");
    CHECK(MockEspIdfUart::g.tx().empty());

    MockEspIdfUart::g.reset();
    MockEspIdfUart::g.writeResponses[0] = 0;  // zero-byte stall
    MockEspIdfUart::g.writeScriptLen = 1U;
    io.write("abc");
    CHECK(MockEspIdfUart::g.tx().empty());
}

TEST_CASE(espidf_adapter_putchar_and_flush_timeouts) {
    EspIdfUartAdapter io{UART_NUM_0, 5U};  // custom flush timeout
    MockEspIdfUart::g.reset();
    io.putChar('z');
    CHECK(MockEspIdfUart::g.tx() == "z");
    io.flush();
    CHECK(MockEspIdfUart::g.flushCalled);
    CHECK(MockEspIdfUart::g.lastFlushTicks == 5U);

    EspIdfUartAdapter ioDefault{UART_NUM_0};  // defaulted timeout == portMAX_DELAY
    MockEspIdfUart::g.reset();
    ioDefault.flush();
    CHECK(MockEspIdfUart::g.lastFlushTicks == portMAX_DELAY);
}

TEST_CASE(espidf_adapter_attach_and_execute) {
    MockEspIdfUart::g.reset();
    MockEspIdfUart::g.queueRx("status\r");
    EspIdfUartAdapter io{UART_NUM_0};
    Console<MinimalConfig> console{"> "};
    attach(console, io);
    CHECK(console.add(kRunCmd));
    drain(console);
    CHECK(MockEspIdfUart::g.tx().find("RUN_OK") != std::string_view::npos);
}

// FullConfig attach + command execution over the adapter (IOutput side). Polling a
// Console<FullConfig> would instantiate its feed/feedEdited editor lambdas in this TU,
// and gcovr scores every per-instantiation copy separately -- so this exercises
// FullConfig via execute() (no feed), leaving Console<FullConfig>::feed coverage to the
// dedicated console tests. "help status" resolves the leaf (its Command::countOf NodeOp).
TEST_CASE(adapter_console_fullconfig_execute) {
    Stream serial;
    ArduinoStreamAdapter io{serial};
    Console<FullConfig> console{"> "};
    attach(console, io);
    CHECK(console.add(kRunCmd));
    static_cast<void>(console.execute("status"));       // dispatch -> RUN_OK via the adapter
    static_cast<void>(console.execute("help status"));  // leaf usage -> Command::countOf
    CHECK(serial.tx().find("RUN_OK") != std::string_view::npos);
    CHECK(serial.tx().find("usage:") != std::string_view::npos);
}
