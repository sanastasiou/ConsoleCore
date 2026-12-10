// expect-error: deleted
#include "ConsoleCore/ArduinoStream.h"

int main() {
    // A temporary Stream cannot be adapted: its lifetime ends at the semicolon.
    static_cast<void>(ConsoleCore::ArduinoStreamAdapter{Stream{}});
    return 0;
}
