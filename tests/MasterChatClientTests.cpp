#include "../src/Chats/MasterChat.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

// Optional argument: the unpacked client, to check the writer against the real bytes.
int main(int argc, char** argv) {
    using namespace MasterChat;
    unsigned char code[sizeof Original];
    std::memcpy(code, Original, sizeof code);
    CHECK(Expected(code));
    CHECK(code[PatchOffset] == 0x06 && code[PatchOffset - 2] == 0x83 && code[PatchOffset - 1] == 0xC0);
    code[PatchOffset] = Fixed;
    CHECK(!Expected(code));  // already patched: not written again
    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        const std::vector<unsigned char> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const unsigned offset = Writer - 0x00400000;  // unpacked image: file offset equals RVA
        CHECK(offset + sizeof Original <= image.size());
        CHECK(Expected(image.data() + offset));
        std::printf("the writer matches %s\n", argv[1]);
    }
    std::printf("MasterChat client tests passed\n");
}
