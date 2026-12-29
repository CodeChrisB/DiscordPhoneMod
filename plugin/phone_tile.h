// Which tile was pressed on the phone's home screen, read from the game itself. VISE tells a script about its tile, but not while it
// believes the phone is away: put away and taken out again quickly, the old home screen reports its end after the new one is up, VISE
// forgets the new one and drops every press until the phone is taken out once more.
// Hooked: the copy of an event from the phone's queue to its script (RVA 0x4035E90), below VISE's own hook, which blanks our events.
// One hook per function: with several mods the first one gets it and tells all of them (event "phone_tile" {id}).
#pragma once
#include <stdint.h>
struct PhoneTile {
    uint32_t tile = 0; uint64_t said = 0;
    // e = {type, index, id, ..}. The pressed tile's id, or 0. The script may read the same event twice.
    uint32_t event(const uint32_t* e, uint64_t now) {
        if (e[0] == 0x984750E7) tile = e[2];                                          // selected
        else if (e[0] == 0xDA4D50F6 && e[2] == tile) tile = 0;                        // no longer selected; can come after the next one
        else if (e[0] == 0xB841988C && e[2] == 0xE15DE0A1 && tile && now - said > 300) { said = now; return tile; }
        return 0;
    }
};
