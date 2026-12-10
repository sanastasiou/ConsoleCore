// fuzz_corpus_driver: a standalone main() that replays every file named on the
// command line through the libFuzzer entry point of the harness it is linked
// against. Apple clang ships no `-fsanitize=fuzzer`, so this is how the checked-in
// corpus is exercised locally under ASan+UBSan; CI links the real libFuzzer driver
// instead and never compiles this file.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

bool feedFile(const char* path) noexcept {
    std::FILE* f = std::fopen(path, "rb");
    if (f == nullptr) {
        std::fprintf(stderr, "corpus-driver: cannot open %s\n", path);
        return false;
    }
    std::vector<std::uint8_t> bytes;
    std::uint8_t chunk[4096];
    for (;;) {
        const std::size_t n = std::fread(chunk, 1U, sizeof(chunk), f);
        bytes.insert(bytes.end(), chunk, chunk + n);
        if (n < sizeof(chunk)) {
            break;
        }
    }
    std::fclose(f);
    LLVMFuzzerTestOneInput(bytes.data(), bytes.size());
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    int replayed = 0;
    for (int i = 1; i < argc; ++i) {
        if (!feedFile(argv[i])) {
            return 1;
        }
        ++replayed;
    }
    std::printf("corpus-driver: replayed %d seed(s)\n", replayed);
    return 0;
}
