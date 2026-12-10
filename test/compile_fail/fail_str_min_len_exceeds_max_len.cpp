// expect-error: validator_error_min_len_exceeds_max_len
#include "ConsoleCore/Validators.h"

constexpr auto kSsid = ConsoleCore::Str("ssid").len(32, 8);

int main() { return static_cast<int>(kSsid.name().size()); }
