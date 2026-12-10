// Static-analysis translation unit: makes clang-tidy / cppcheck / MISRA analyse both
// strictly-opt-in platform adapter headers (and their Arduino / ESP-IDF mock headers)
// in one context. Never compiled into the unit-test binary.
#include "ConsoleCore/ArduinoStream.h"

#include "ConsoleCore/EspIdfUart.h"
