// Self-check of phone_tile.h:  cl /std:c++20 /EHsc test_tile.cpp && test_tile
#include "../plugin/phone_tile.h"
#include <cstdio>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main() {
    PhoneTile p; const uint32_t F = 0x984750E7, L = 0xDA4D50F6, S = 0xB841988C, GO = 0xE15DE0A1;
    auto ev = [&](uint32_t t, uint32_t id, uint64_t now) { uint32_t e[6] = {t, 0, id}; return p.event(e, now); };
    CHECK(!ev(S, GO, 1000));                                // nothing selected yet
    ev(F, 7, 1000); CHECK(ev(S, GO, 1100) == 7); CHECK(!ev(S, GO, 1110));  // read twice = one press
    ev(F, 8, 2000); ev(L, 7, 2000); CHECK(ev(S, GO, 2100) == 8);           // the loss of the old one comes late
    CHECK(!ev(S, 0x728E4B44, 3000));                        // another press (exit)
    ev(L, 8, 4000); CHECK(!ev(S, GO, 5000));
    puts("ok"); return 0;
}
