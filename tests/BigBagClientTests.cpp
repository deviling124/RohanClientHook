// Slot searches over a fake inventory. No game code runs.
#include "../src/BigBag/Policy.h"
#include <cstdio>
#include <cstdlib>

using namespace BigBagPolicy;
namespace {
unsigned checks = 0;
void Check(bool ok, const char* label) {
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", label); std::exit(1); }
}
}

int main() {
    int items[Bags][512]{}, sizes[Bags]{};
    const auto count = [&](int b) { return sizes[b]; };
    const auto item = [&](int b, int s) { return items[b][s] ? &items[b][s] : nullptr; };

    sizes[1] = 6;
    for (int s = 0; s < 10; ++s) items[1][s] = 1;
    Check(FirstEmpty(sizes[1], [&](int s) { return item(1, s); }) == 10, "small bags keep the stock 30 slot search");
    for (int s = 0; s < 45; ++s) items[2][s] = 1;
    Check(FirstEmpty(60, [&](int s) { return item(2, s); }) == 45, "empty slot past 30");
    for (int s = 0; s < 60; ++s) items[2][s] = 1;
    Check(FirstEmpty(60, [&](int s) { return item(2, s); }) == NoSlot, "full 60 slot bag");
    Check(FirstEmpty(30, [&](int s) { return item(2, s); }) == NoSlot, "full 30 slot bag");

    sizes[11] = 60;
    items[11][59] = 77;
    int bag = -1, slot = -1;
    const auto is77 = [](const int* found) { return *found == 77; };
    Check(Find(count, item, is77, &bag, &slot) == &items[11][59] && bag == 11 && slot == 59, "item in the last slot");
    sizes[11] = 30;
    bag = slot = -1;
    Check(!Find(count, item, is77, &bag, &slot) && bag == -1 && slot == -1, "past a 30 slot bag is not searched");
    bool sizesMatch = true;
    for (int i = 0; i < BigSizes; ++i) sizesMatch = sizesMatch && SizeIndex(SizeAt(i)) == i;
    Check(sizesMatch && SizeAt(0) == 36 && SizeAt(BigSizes - 1) == BigSlots, "36 to 60 each have a window");
    Check(SizeIndex(30) < 0 && SizeIndex(0) < 0 && SizeIndex(40) < 0 && SizeIndex(66) < 0, "no window otherwise");
    std::printf("BigBag client tests passed (%u checks)\n", checks);
}
