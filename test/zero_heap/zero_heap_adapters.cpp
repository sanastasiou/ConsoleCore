// Zero-heap proof binary for the two strictly-opt-in platform adapters
// (ArduinoStream.h, EspIdfUart.h). It is compiled with ONLY -Isrc -Itest/mocks
// (scripts/ci/native_gcc_zero_heap.sh): the Arduino/ESP-IDF mocks are 100%
// zero-heap, so this object must import no heap / printf entry point, and it
// links only against the same --wrap=malloc,calloc,realloc,free + poisoned
// operator new archive as the core proof. It then runs and checks results.
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "ConsoleCore.h"
#include "ConsoleCore/ArduinoStream.h"
#include "ConsoleCore/EspIdfUart.h"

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

int main() {
    int failures = 0;
    const auto expect = [&failures](bool ok) noexcept { failures += ok ? 0 : 1; };

    // --- ArduinoStreamAdapter: readByte / write / putChar / flush -------------
    {
        Stream serial;
        serial.setAvailable(0);
        ArduinoStreamAdapter io{serial};
        expect(io.readByte() == -1);

        serial.queueRx(std::string_view{"\x00\x7F\x80\xFF", 4U});
        serial.setAvailable(4);
        expect(io.readByte() == 0);
        expect(io.readByte() == 127);
        expect(io.readByte() == 128);  // 0x80 stays positive
        expect(io.readByte() == 255);  // 0xFF stays positive: no signed-char sign extension

        serial.setAvailable(5);
        serial.forceReadNegative(true);  // available() > 0 but read() reports -1
        expect(io.readByte() == -1);

        serial.clearTx();
        io.write(std::string_view{});  // empty: the retry loop never runs
        expect(serial.tx().empty());
        io.write("hey");  // unscripted: the stream accepts the whole request
        expect(serial.tx() == "hey");
        io.putChar('!');
        expect(serial.tx() == "hey!");
        io.flush();
        expect(serial.flushCount() == 1);

        serial.clearTx();
        serial.scriptWrites({3U, 2U});  // partial write: 3 of 5, then the 2-byte tail
        io.write("abcde");
        expect(serial.tx() == "abcde");
        expect(serial.writeCalls() == 2U);

        serial.clearTx();
        serial.scriptWrites({0U});  // a zero-progress driver must not spin the loop
        io.write("abc");
        expect(serial.tx().empty());
        expect(serial.writeCalls() == 1U);

        serial.clearTx();
        serial.scriptWrites({99U});  // a driver claiming more than asked must not overshoot
        io.write("hello");
        expect(serial.tx() == "hello");
        expect(serial.writeCalls() == 1U);
        serial.clearWriteScript();
    }

    // --- ArduinoStreamAdapter: attach + console.poll() end-to-end -------------
    {
        Stream serial;
        serial.queueRx("status\r");
        serial.setAvailable(1);
        ArduinoStreamAdapter io{serial};
        Console<MinimalConfig> console{"> "};
        attach(console, io);
        expect(console.add(kRunCmd));
        drain(console);
        expect(serial.tx().find("RUN_OK") != std::string_view::npos);
    }

    // --- EspIdfUartAdapter: readByte / write / putChar / flush ----------------
    {
        MockEspIdfUart::g.reset();
        EspIdfUartAdapter io{UART_NUM_0};
        MockEspIdfUart::g.readReturn = 0;  // nothing received
        expect(io.readByte() == -1);
        MockEspIdfUart::g.readReturn = 1;
        MockEspIdfUart::g.rxByte = 0xAB;  // high byte preserved, no sign extension
        expect(io.readByte() == 0xAB);
        MockEspIdfUart::g.readReturn = -1;  // driver error
        expect(io.readByte() == -1);

        MockEspIdfUart::g.reset();
        io.write(std::string_view{});  // empty: the write loop never runs
        expect(MockEspIdfUart::g.tx().empty());
        io.write("abc");  // unscripted: driver reports the whole request
        expect(MockEspIdfUart::g.tx() == "abc");

        MockEspIdfUart::g.reset();
        MockEspIdfUart::g.writeResponses[0] = 2;  // short write: advance 2 < 5
        MockEspIdfUart::g.writeResponses[1] = 3;  // advances to the end of the 3-char remainder
        MockEspIdfUart::g.writeScriptLen = 2U;
        io.write("abcde");
        expect(MockEspIdfUart::g.tx() == "abcde");

        MockEspIdfUart::g.reset();
        EspIdfUartAdapter ioTimeout{UART_NUM_0, 5U};  // custom flush timeout
        ioTimeout.putChar('z');
        expect(MockEspIdfUart::g.tx() == "z");
        ioTimeout.flush();
        expect(MockEspIdfUart::g.flushCalled);
        expect(MockEspIdfUart::g.lastFlushTicks == 5U);
    }

    // --- EspIdfUartAdapter: attach + console.poll() end-to-end ----------------
    {
        MockEspIdfUart::g.reset();
        MockEspIdfUart::g.queueRx("status\r");
        EspIdfUartAdapter io{UART_NUM_0};
        Console<MinimalConfig> console{"> "};
        attach(console, io);
        expect(console.add(kRunCmd));
        drain(console);
        expect(MockEspIdfUart::g.tx().find("RUN_OK") != std::string_view::npos);
    }

    std::fputs(failures == 0 ? "zero-heap adapters binary: all adapter paths exercised, results correct\n"
                             : "zero-heap adapters binary: WRONG RESULTS\n",
               stdout);
    return failures;
}