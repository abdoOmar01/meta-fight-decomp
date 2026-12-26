/* Sound: requests from the game. */
#include "game.h"
#include "funcs.h"

#define REQUESTS 8

/* each sound once per frame, up to 8 */
void play_sound(u8 number) {
    sound_wanted = number;
    for (int i = REQUESTS - 1; i >= 0; i--) {
        if (sound_requests[i] == number) return;
        if (!sound_requests[i]) { sound_requests[i] = number; return; }
    }
}

ENTRY(f_7_EC26, .keeps = X | Y) { play_sound(rA); }

/* ---- music of an area ---- */
void stop_sound(void) {
    map_bank(5);
    call_6502(0xBFE5);
    map_bank(object_bank);
}

ENTRY(f_7_EC1C, .keeps = X | Y) { stop_sound(); }
ALSO(f_7_EC5F, f_7_EC64)

#define AREA_MUSIC 0xCD48
void play_area_music(void) {
    stop_sound();
    play_sound(rd(AREA_MUSIC + (area & 7)));
}

ENTRY(f_7_CD3A) { play_area_music(); }
