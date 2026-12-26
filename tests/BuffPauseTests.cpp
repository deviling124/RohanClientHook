#include "../src/BuffPause/BuffPause.h"
#include "../src/BuffPause/BuffPauseStore.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

namespace {
int failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { ++failures; std::printf("FAILED: %s\n", what); }
}
std::uint32_t Left(const unsigned char* record, std::uint32_t now) {  // as 0x005C6BF0 works it out
    std::uint32_t start = 0, whole = 0;
    std::memcpy(&start, record + 3, 4);
    std::memcpy(&whole, record + 12, 4);
    return start - now + whole;
}
}

int main(int argc, char** argv) {
    using namespace BuffPauseWire;
    unsigned char body[HeaderSize + MaxText]{};
    std::size_t size = 0;
    Message got;
    Check(Encode({0xA0B5, true, 1799000}, body, sizeof body, size) && Decode(body, size, got) && got.skill == 0xA0B5 &&
          got.paused && got.left == 1799000, "a stopped effect survives the wire");
    Check(!Decode(body, size - 1, got) && !got.skill, "a short packet is refused");
    body[9] = 4;
    Check(!IsPausePacket(body, size), "another kind is not ours");
    Check(Encode({0xA0B5, false, 0}, body, sizeof body, size) && Decode(body, size, got) && !got.paused, "off survives the wire");
    Check(!Encode({0, true, 5}, body, sizeof body, size) && !Encode({1, true, 0}, body, sizeof body, size) &&
          !Encode({1, true, MaxLeftMs + 1}, body, sizeof body, size), "senseless messages are not sent");

    BuffPause::Store store;
    Check(!store.Current(0).skill, "nothing is stopped at first");
    store.Apply({0xA0B5, true, 60000}, 1000);
    Check(store.Current(7999).left == 60000 && !store.Current(8000).skill, "it runs on when the server goes quiet");
    store.Apply({0xA0B4, false, 0}, 1000);
    Check(store.Current(2000).skill == 0xA0B5, "another effect's off changes nothing");
    store.Apply({0xA0B5, false, 0}, 1000);
    Check(!store.Current(2000).skill, "off lets it run");

    unsigned char record[32]{};
    const std::uint32_t whole = 1800000;
    std::memcpy(record + 12, &whole, 4);
    for (const std::uint32_t now : {5000000u, 9000000u, 1000u}) {  // the last one: just after the clock's wrap
        BuffPause::Hold(record, 600000, now);
        Check(Left(record, now) == 600000, "the icon stays at the time left");
    }
    BuffPause::Hold(record, whole + 500, 5000000);
    Check(Left(record, 5000000) == whole, "never more than the whole time, or the icon loses its text");

    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        const std::vector<char> raw((std::istreambuf_iterator<char>(file)), {});
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(raw.data());
        std::vector<unsigned char> image;
        if (raw.size() > sizeof *dos) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(raw.data() + dos->e_lfanew);
            image.resize(nt->OptionalHeader.SizeOfImage);
            const auto* section = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
                if (section->PointerToRawData + section->SizeOfRawData <= raw.size() &&
                    section->VirtualAddress + section->SizeOfRawData <= image.size())
                    std::memcpy(image.data() + section->VirtualAddress, raw.data() + section->PointerToRawData, section->SizeOfRawData);
        }
        Check(!image.empty() && BuffPause::MatchesReference(image.data()), "the addresses match the reference client");
    }
    std::printf(failures ? "%d failed\n" : "Buff pause tests passed\n", failures);
    return failures != 0;
}
