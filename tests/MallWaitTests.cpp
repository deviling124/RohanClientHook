#include "../src/MallWindow/MallWait.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

using namespace MallWait;

namespace {

unsigned char* code = nullptr;  // both code pieces, copied into memory that can run
constexpr unsigned TotalAt = 64;

// Runs the client's own SetWait on a fake window and returns the wait it stores.
int RunError(bool empty) {
    static unsigned char window[0x200];
    std::memset(window, 0xCC, sizeof window);
    using Fn = void(__fastcall*)(void*, void*, int);  // thiscall with one stack argument
    reinterpret_cast<Fn>(code)(window, nullptr, empty ? 1 : 0);
    return *reinterpret_cast<int*>(window + 0x120);
}

// Runs the client's own instructions of 0x68FD10; they take the total in edi and the window in esi.
int RunTotal(int total) {
    static unsigned char window[0x200];
    std::memset(window, 0xCC, sizeof window);
    unsigned char* const at = window;
    unsigned char* const entry = code + TotalAt;
    __asm {
        push esi
        push edi
        mov eax, entry
        mov esi, at
        mov edi, total
        call eax
        pop edi
        pop esi
    }
    return *reinterpret_cast<int*>(window + 0x120);
}

} // namespace

// Optional argument: a client executable whose sections are not packed, to check against the real bytes.
int main(int argc, char** argv) {
    code = static_cast<unsigned char*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(code);
    std::memcpy(code, ErrorOriginal, sizeof ErrorOriginal);
    std::memcpy(code + TotalAt, TotalOriginal, sizeof TotalOriginal);
    code[TotalAt + sizeof TotalOriginal] = 0xC3;  // ret
    CHECK(Expected(code, code + TotalAt));

    // The stock client: 10 seconds when empty, 1 with items.
    CHECK(RunError(true) == 10 && RunError(false) == 1);
    CHECK(RunTotal(0) == 10 && RunTotal(1) == 1 && RunTotal(31) == 1);

    for (const Patch& patch : Patches) {
        const bool error = patch.address < TotalWait;
        code[error ? patch.address - ErrorWait : TotalAt + patch.address - TotalWait] = patch.value;
    }
    FlushInstructionCache(GetCurrentProcess(), code, 4096);
    CHECK(RunError(true) == 1 && RunError(false) == 1);
    CHECK(RunTotal(0) == 1 && RunTotal(1) == 1 && RunTotal(31) == 1);
    CHECK(!Expected(code, code + TotalAt));  // already patched: not written again

    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        const std::vector<unsigned char> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        CHECK(image.size() > 0x1000);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
            image.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(image.data())->e_lfanew);
        const auto at = [&](unsigned address) -> const unsigned char* {
            const unsigned rva = address - 0x00400000;
            const auto* section = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
                if (rva >= section->VirtualAddress && rva + 32 <= section->VirtualAddress + section->SizeOfRawData)
                    return image.data() + section->PointerToRawData + rva - section->VirtualAddress;
            return nullptr;
        };
        CHECK(at(ErrorWait) && at(TotalWait));
        CHECK(Expected(at(ErrorWait), at(TotalWait)));
        std::printf("both places match %s\n", argv[1]);
    }
    std::printf("MallWait tests passed\n");
}
