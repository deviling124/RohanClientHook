#include "../src/SkillPanel/HeroPanel.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

// Optional argument: the unpacked client, to check the ten sites against the real bytes.
int main(int argc, char** argv) {
    using namespace HeroPanel;
    unsigned char code[7] = {0x6A, 0x15, 0xE8, 0, 0, 0, 0};
    const unsigned at = Calls[0];
    const int relative = static_cast<int>(FlagCheck - (at + PatchSize));
    std::memcpy(code + 3, &relative, 4);
    CHECK(Expected(code, at));
    CHECK(!Expected(code, at + 1));
    code[1] = 0x14;
    CHECK(!Expected(code, at));
    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        const std::vector<unsigned char> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(!image.empty());
        for (const unsigned call : Calls) {
            const unsigned offset = call - 0x00400000;      // unpacked image: file offset equals RVA
            CHECK(offset + PatchSize <= image.size());
            CHECK(Expected(image.data() + offset - 2, call));
        }
        std::printf("all ten sites match %s\n", argv[1]);
    }
    std::printf("HeroPanel client tests passed\n");
}
